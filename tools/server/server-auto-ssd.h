#pragma once
// Private server-only persistence; no common/llama/HIP ABI or parameter changes.
#include "hash/hash.h"
#include "nlohmann/json.hpp"
extern "C" {
#include "hash/sha256/sha256.h"
}
#include <array>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <atomic>
#include <memory>
#include <vector>
#include <set>
#include <sstream>
#include <stdexcept>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#include <psapi.h>
#endif

namespace server_auto_ssd {
using json = nlohmann::json;
namespace fs = std::filesystem;
// Decimal GB: disk ceiling is independent of the bounded streaming workspace.
constexpr uint64_t max_file_limit = 80000000000ull;
constexpr uint64_t max_model_limit = 80000000000ull;
constexpr uint64_t disk_reserve = 20000000000ull;
constexpr uint64_t disk_commit_margin = 1024ull*1024;
inline bool disk_admit(uint64_t bytes,uint64_t available) {
 return bytes>0 && bytes<=available && available-bytes>=disk_reserve+disk_commit_margin;
}
// Keep a 512 MiB emergency free-RAM floor. The bounded transfer workspace is
// accounted separately so an otherwise eligible snapshot is not refused by
// the former 2.5 GiB reserve when the runtime is still within its 10 GB cap.
constexpr uint64_t ram_reserve = 512ull*1024*1024;
constexpr uint64_t legacy_ram_reserve = 2560ull*1024*1024;
// Bound the actual restore workspace: 32 MiB transfer descriptors, 16 MiB
// token envelope, 8 MiB transfer buffer, 1 MiB spool buffer, plus allocator
// and parser headroom. Keep this separate from the 512 MiB emergency floor.
constexpr uint64_t stream_workspace = 96ull*1024*1024;
constexpr uint64_t max_token_envelope_bytes = 16ull*1024*1024;
constexpr uint64_t process_ram_limit = 10000000000ull;
constexpr size_t max_policy_entries = 256;
constexpr uint64_t policy_schema = 4;
constexpr size_t max_prefix_count = 1000000;
constexpr const char * prefix_mode = "incremental_pre_prompt_v1";
constexpr const char * formatter_prefix_mode = "full_pre_prompt_v1";
inline std::string lower(std::string v) { for (auto & c:v) c=char(std::tolower(static_cast<unsigned char>(c))); return v; }
inline std::string canonical(const std::string & p) { return lower(fs::canonical(fs::u8path(p)).generic_u8string()); }
inline bool hex64(const std::string & s) { return s.size()==64 && s.find_first_not_of("0123456789abcdef")==std::string::npos; }
inline std::string digest(const std::string & s) { return hash_sha256_hex(s.data(),s.size()); }
// Per-model folders add a full SHA-256 component. Preserve the same physical
// namespace and generation names when a user's chosen path exceeds MAX_PATH.
inline fs::path cache_io_path(const fs::path &p) {
#if defined(_WIN32)
 auto absolute=fs::absolute(p);absolute.make_preferred();const auto value=absolute.native();
 if(value.rfind(L"\\\\?\\",0)==0)return absolute;
 if(value.rfind(L"\\\\",0)==0)return fs::path(std::wstring(L"\\\\?\\UNC\\")+value.substr(2));
 return fs::path(std::wstring(L"\\\\?\\")+value);
#else
 return p;
#endif
}
inline uint64_t available_ram() {
#if defined(_WIN32)
 MEMORYSTATUSEX m{};m.dwLength=sizeof(m);return GlobalMemoryStatusEx(&m)?m.ullAvailPhys:0;
#else
 return 0;
#endif
}
inline uint64_t process_ram() {
#if defined(_WIN32)
 using query_type=BOOL (WINAPI *)(HANDLE,PPROCESS_MEMORY_COUNTERS,DWORD);
 static const auto query=reinterpret_cast<query_type>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"K32GetProcessMemoryInfo"));
 PROCESS_MEMORY_COUNTERS counters{};counters.cb=sizeof(counters);
 return query && query(GetCurrentProcess(),&counters,sizeof(counters))?uint64_t(counters.WorkingSetSize):UINT64_MAX;
#else
 return 0;
#endif
}
inline fs::path default_policy_file(std::string &reason) {
#if defined(_WIN32)
 std::array<wchar_t,32768> local{};const DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",local.data(),DWORD(local.size()));
 fs::path base;
 if(n>0 && n<local.size())base=fs::path(std::wstring(local.data(),n));
 if(base.empty()) {
  std::array<wchar_t,32768> user{};const DWORD u=GetEnvironmentVariableW(L"USERPROFILE",user.data(),DWORD(user.size()));
  if(u>0 && u<user.size())base=fs::path(std::wstring(user.data(),u))/L"AppData"/L"Local";
 }
 if(base.empty()){reason="LOCALAPPDATA and USERPROFILE are unavailable";return {};}
 try {
  const auto root=cache_io_path(base/L"llama.cpp"/L"auto-ssd-cache");
  const auto data=root/L"data";fs::create_directories(data);
  const auto policy=root/L"policy.json";
  const json initial={{"schema",policy_schema},{"prefix_mode",prefix_mode},
      {"cache_dir",data.u8string()},{"max_file_bytes",max_file_limit},
      {"max_model_bytes",max_model_limit},{"reserve_ram_bytes",ram_reserve},{"entries",json::array()}};
  const auto bytes=initial.dump(2);
  HANDLE file=CreateFileW(policy.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(file==INVALID_HANDLE_VALUE){if(GetLastError()==ERROR_FILE_EXISTS || GetLastError()==ERROR_ALREADY_EXISTS)return policy;throw std::runtime_error("could not create default SSD policy");}
  DWORD written=0;const bool ok=WriteFile(file,bytes.data(),DWORD(bytes.size()),&written,nullptr)!=0 && written==bytes.size() && FlushFileBuffers(file)!=0;
  CloseHandle(file);
  if(!ok){DeleteFileW(policy.c_str());throw std::runtime_error("could not flush default SSD policy");}
  reason.clear();return policy;
 }catch(const std::exception &e){reason=e.what();return {};}
#else
 (void)reason;return {};
#endif
}
inline std::string runtime_policy_path(std::string &reason) {
 const char *configured=std::getenv("LLAMA_AUTO_SSD_CACHE_POLICY");
 if(configured && *configured){reason.clear();return configured;}
 // Backward compatibility for previously packaged launchers; the runtime
 // itself no longer depends on an Msty-specific environment variable.
 configured=std::getenv("MSTY_AUTO_SSD_CACHE_POLICY");
 if(configured && *configured){reason.clear();return configured;}
 return default_policy_file(reason).u8string();
}
inline const char * admission_reason(uint64_t bytes,uint64_t free_ram,uint64_t resident=0) {
 if(bytes==0 || bytes>max_file_limit)return "snapshot exceeds the 80 GB file limit or is empty";
 if(free_ram<stream_workspace+ram_reserve)return "bounded SSD workspace would violate the available-RAM reserve";
 if(resident>process_ram_limit-stream_workspace)return "bounded SSD workspace would exceed the process RAM allowance";
 return nullptr;
}
inline std::string admission_detail(uint64_t bytes,uint64_t free_ram,uint64_t resident=0) {
 const auto *reason=admission_reason(bytes,free_ram,resident);if(!reason)return {};
 return std::string(reason)+" (snapshot_bytes="+std::to_string(bytes)+
  ", available_ram_bytes="+std::to_string(free_ram)+
  ", required_available_ram_bytes="+std::to_string(ram_reserve+stream_workspace)+
  ", process_working_set_bytes="+std::to_string(resident)+
  ", process_allowance_bytes="+std::to_string(process_ram_limit-stream_workspace)+")";
}
inline bool admit(uint64_t bytes,uint64_t free_ram,uint64_t resident=0) { return admission_reason(bytes,free_ram,resident)==nullptr; }
inline bool saved_size_matches(uint64_t wrote,uint64_t bytes,uint64_t estimated) { return wrote>0 && bytes==wrote && bytes<=estimated && bytes<=max_file_limit; }
inline bool post_save_admit(uint64_t free_ram,uint64_t resident=0) { return free_ram>=ram_reserve && resident<=process_ram_limit; }
inline bool valid_policy_ram_reserve(uint64_t configured) { return configured==ram_reserve || configured==legacy_ram_reserve; }
inline size_t uncached_tokens(size_t incoming,size_t reused) { return reused<=incoming?incoming-reused:incoming; }
inline bool exact_prefix(size_t incoming,size_t saved,size_t common) { return saved>0 && saved<=max_prefix_count && incoming>saved && common==saved; }
inline bool can_restore(bool enabled,bool processing,bool selected,bool same_task,bool generating,size_t live,size_t processed,size_t queued) { (void)live;return enabled && !generating && queued==0 && (!processing || (selected && same_task && processed==0)); }
// The disk cache may be more useful than an unrelated warm auxiliary request.
// Compare causal prefix lengths, never total live-token counts or tool hashes.
inline bool prefer_restore(size_t saved,size_t live_common,size_t incoming) { return incoming>1 && saved>0 && saved<incoming && saved<=max_prefix_count && saved>std::min(live_common,incoming-1); }
inline size_t safe_lcp_keep(size_t lcp,size_t incoming,size_t alignment,bool dense) {
 if(!dense || incoming<2 || alignment==0 || alignment>128)return 0;
 const auto bound=std::min(lcp,incoming-1);const auto keep=bound-bound%alignment;return bound-keep<=127?keep:0;
}
inline bool should_split(bool pending,size_t count,size_t target) { return pending && target>0 && count==target; }
inline std::string sha_file_legacy(const fs::path & p,uint64_t limit=UINT64_MAX) {
 std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("cannot hash file");
 sha256_t h;sha256_init(&h);std::array<char,64*1024> b{};uint64_t n=0;
 while(n<limit && f){const auto want=size_t(std::min<uint64_t>(b.size(),limit-n));f.read(b.data(),std::streamsize(want));const size_t got=size_t(f.gcount());if(!got)break;sha256_update(&h,reinterpret_cast<const unsigned char *>(b.data()),got);n+=got;}
 if(limit!=UINT64_MAX && n!=limit)throw std::runtime_error("short fingerprint input");
 if(f.bad())throw std::runtime_error("fingerprint read failed");unsigned char out[32];sha256_final(&h,out);static const char x[]="0123456789abcdef";std::string r;for(auto c:out){r+=x[c>>4];r+=x[c&15];}return r;
}
// Windows chooses its accelerated SHA-256 implementation. Resolve dynamically
// so this private server change adds no import-library or runtime ABI dependency.
// If CNG is unavailable, retain the identical portable digest implementation.
inline bool sha_file_cng(const fs::path &p,uint64_t limit,std::string &result) {
#if defined(_WIN32)
 struct api {
  HMODULE module=LoadLibraryW(L"bcrypt.dll");
  decltype(&BCryptOpenAlgorithmProvider) open=nullptr;
  decltype(&BCryptCloseAlgorithmProvider) close=nullptr;
  decltype(&BCryptGetProperty) property=nullptr;
  decltype(&BCryptCreateHash) create=nullptr;
  decltype(&BCryptHashData) update=nullptr;
  decltype(&BCryptFinishHash) finish=nullptr;
  decltype(&BCryptDestroyHash) destroy=nullptr;
  api(){if(!module)return;
   open=reinterpret_cast<decltype(open)>(GetProcAddress(module,"BCryptOpenAlgorithmProvider"));
   close=reinterpret_cast<decltype(close)>(GetProcAddress(module,"BCryptCloseAlgorithmProvider"));
   property=reinterpret_cast<decltype(property)>(GetProcAddress(module,"BCryptGetProperty"));
   create=reinterpret_cast<decltype(create)>(GetProcAddress(module,"BCryptCreateHash"));
   update=reinterpret_cast<decltype(update)>(GetProcAddress(module,"BCryptHashData"));
   finish=reinterpret_cast<decltype(finish)>(GetProcAddress(module,"BCryptFinishHash"));
   destroy=reinterpret_cast<decltype(destroy)>(GetProcAddress(module,"BCryptDestroyHash"));
  }
 };
 static const api cng;
 if(!cng.open || !cng.close || !cng.property || !cng.create || !cng.update || !cng.finish || !cng.destroy)return false;
 std::array<unsigned char,4096> object{};
 struct handles {
  const api &functions;BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
  ~handles(){if(hash)functions.destroy(hash);if(algorithm)functions.close(algorithm,0);}
 } owned{cng};
 if(cng.open(&owned.algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
 ULONG object_bytes=0,digest_bytes=0,copied=0;
 if(cng.property(owned.algorithm,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&object_bytes),sizeof(object_bytes),&copied,0)<0 || copied!=sizeof(object_bytes))return false;
 if(cng.property(owned.algorithm,BCRYPT_HASH_LENGTH,reinterpret_cast<PUCHAR>(&digest_bytes),sizeof(digest_bytes),&copied,0)<0 || copied!=sizeof(digest_bytes) || digest_bytes!=32)return false;
 if(object_bytes>object.size() || cng.create(owned.algorithm,&owned.hash,object.data(),object_bytes,nullptr,0,0)<0)return false;
 std::ifstream stream(p,std::ios::binary);if(!stream)throw std::runtime_error("cannot hash file");
 std::array<char,64*1024> buffer{};uint64_t count=0;
 while(count<limit && stream){const auto want=size_t(std::min<uint64_t>(buffer.size(),limit-count));stream.read(buffer.data(),std::streamsize(want));const auto got=size_t(stream.gcount());if(!got)break;
  if(cng.update(owned.hash,reinterpret_cast<PUCHAR>(buffer.data()),ULONG(got),0)<0)return false;count+=got;
 }
 if(limit!=UINT64_MAX && count!=limit)throw std::runtime_error("short fingerprint input");
 if(stream.bad())throw std::runtime_error("fingerprint read failed");
 std::array<unsigned char,32> digest{};if(cng.finish(owned.hash,digest.data(),ULONG(digest.size()),0)<0)return false;
 static const char hex[]="0123456789abcdef";result.clear();result.reserve(64);
 for(const auto value:digest){result+=hex[value>>4];result+=hex[value&15];}return true;
#else
 (void)p;(void)limit;(void)result;return false;
#endif
}
inline std::string sha_file(const fs::path &p,uint64_t limit=UINT64_MAX) {
 std::string result;if(sha_file_cng(p,limit,result))return result;return sha_file_legacy(p,limit);
}
inline json facts(const std::string & path) {
 const auto name=canonical(path);
#if defined(_WIN32)
 WIN32_FILE_ATTRIBUTE_DATA d{};if(!GetFileAttributesExW(fs::u8path(name).c_str(),GetFileExInfoStandard,&d) || (d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))throw std::runtime_error("identity file is unavailable");
 const uint64_t size=(uint64_t(d.nFileSizeHigh)<<32)|d.nFileSizeLow;const uint64_t t=(uint64_t(d.ftLastWriteTime.dwHighDateTime)<<32)|d.ftLastWriteTime.dwLowDateTime;
 return {{"path",name},{"size",size},{"mtime",std::to_string(t)}};
#else
 throw std::runtime_error("native SSD policy is Windows-only");
#endif
}
// Native-owned external shard generations. Pins precede model loading and remain
// alive through every copied cache policy; no launcher/policy-supplied hash is trusted.
struct auxiliary_inputs {
 json manifest;
#if defined(_WIN32)
 struct generation {
  HANDLE handle=INVALID_HANDLE_VALUE; std::string path; BY_HANDLE_FILE_INFORMATION info{};
  ~generation(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
 };
 std::vector<std::shared_ptr<generation>> files;
 static bool same(const BY_HANDLE_FILE_INFORMATION &a,const BY_HANDLE_FILE_INFORMATION &b) {
  return a.dwVolumeSerialNumber==b.dwVolumeSerialNumber && a.nFileIndexHigh==b.nFileIndexHigh && a.nFileIndexLow==b.nFileIndexLow &&
   a.nFileSizeHigh==b.nFileSizeHigh && a.nFileSizeLow==b.nFileSizeLow &&
   a.ftLastWriteTime.dwHighDateTime==b.ftLastWriteTime.dwHighDateTime && a.ftLastWriteTime.dwLowDateTime==b.ftLastWriteTime.dwLowDateTime;
 }
#endif
 void validate() const {
#if defined(_WIN32)
  for(const auto &f:files){
   BY_HANDLE_FILE_INFORMATION held{},current{};
   HANDLE probe=CreateFileW(fs::u8path(f->path).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
   if(probe==INVALID_HANDLE_VALUE)throw std::runtime_error("external shard path generation unavailable");
   const bool ok=GetFileInformationByHandle(f->handle,&held) && GetFileInformationByHandle(probe,&current) && same(f->info,held) && same(f->info,current);
   CloseHandle(probe);if(!ok)throw std::runtime_error("external shard generation changed; reload model before SSD reuse");
  }
#endif
 }
 static std::shared_ptr<auxiliary_inputs> prepare(std::vector<std::string> &paths,int lazy_mode,const json &speculation=json::object()) {
  if(paths.size()<2 && speculation.empty())return {};
#if defined(_WIN32)
  auto result=std::make_shared<auxiliary_inputs>();json rows=json::array();std::set<std::string> seen{canonical(paths.front())};
  for(size_t i=1;i<paths.size();++i){
   const auto name=canonical(paths[i]);if(!seen.insert(name).second)continue;
   auto file=std::make_shared<generation>();file->path=name;
   file->handle=CreateFileW(fs::u8path(name).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
   if(file->handle==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(file->handle,&file->info) || (file->info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))throw std::runtime_error("cannot pin external model shard generation");
   // Existing accelerated SHA helper streams only64KiB at a time. The live read
   // handle denies write/delete throughout hashing, model load and cache reuse.
   auto row=facts(name);row["sha256"]=sha_file(fs::u8path(name));
   row["volume_serial"]=file->info.dwVolumeSerialNumber;
   row["file_index"]=(uint64_t(file->info.nFileIndexHigh)<<32)|file->info.nFileIndexLow;
   rows.push_back(std::move(row));result->files.push_back(std::move(file));paths[i]=name;
  }
  if(rows.empty() && speculation.empty())return {};
  result->manifest={{"version",1},{"lazy_mode",lazy_mode},{"files",rows}};if(!speculation.empty())result->manifest["speculation"]=speculation;result->validate();return result;
#else
  (void)lazy_mode;(void)speculation;return {}; // Native automatic SSD policy is Windows-only.
#endif
 }
};
inline void bind_auxiliary(json &identity,const std::shared_ptr<const auxiliary_inputs> &actual,bool supplied) {
 if(actual){actual->validate();if(supplied && (!identity.contains("auxiliary_inputs") || identity.at("auxiliary_inputs")!=actual->manifest))throw std::runtime_error("external shard identity missing or mismatched; legacy PLE snapshot is incompatible");identity["auxiliary_inputs"]=actual->manifest;}
 else if(identity.contains("auxiliary_inputs"))throw std::runtime_error("policy external shards are absent from loaded model");
}

// An owned sibling is used only as a streaming bridge to the native sequence
// file APIs. Never stage an entire owned draft KV state in a RAM vector.
struct draft_file {
 fs::path path;
 explicit draft_file(const fs::path &base) {
  static std::atomic<uint64_t> sequence{0};
  for(unsigned attempt=0;attempt<16;++attempt) {
   path=cache_io_path(fs::path(base.u8string()+".draft-"+std::to_string(
#if defined(_WIN32)
    GetCurrentProcessId()
#else
    0
#endif
   )+"-"+std::to_string(++sequence)));
#if defined(_WIN32)
   HANDLE h=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,nullptr);
   if(h!=INVALID_HANDLE_VALUE){CloseHandle(h);return;}
   if(GetLastError()!=ERROR_FILE_EXISTS && GetLastError()!=ERROR_ALREADY_EXISTS)break;
#else
   if(!fs::exists(path)){std::ofstream f(path,std::ios::binary);if(f)return;}
#endif
  }
  path.clear();throw std::runtime_error("could not create owned draft state bridge");
 }
 ~draft_file(){if(!path.empty()){std::error_code ignored;fs::remove(path,ignored);}}
 draft_file(const draft_file&)=delete;draft_file&operator=(const draft_file&)=delete;
};
inline void copy_range(std::istream &in,std::ostream &out,uint64_t bytes) {
 std::array<char,64*1024> buffer{};
 while(bytes){const auto n=size_t(std::min<uint64_t>(bytes,buffer.size()));in.read(buffer.data(),std::streamsize(n));if(!in)throw std::runtime_error("truncated draft state range");out.write(buffer.data(),std::streamsize(n));if(!out)throw std::runtime_error("draft state range write failed");bytes-=n;}
}
constexpr uint32_t draft_magic=0x54464453,draft_stream_version=2;
constexpr uint64_t max_spec_state=16ull*1024*1024;
inline size_t append_draft_file(const fs::path &file,const fs::path &draft,const std::vector<uint8_t> &spec) {
 const uint64_t bytes=draft.empty()?0:fs::file_size(draft);if(spec.size()>max_spec_state)throw std::runtime_error("speculative appendix exceeds bounded workspace");
 if(bytes>max_file_limit-24-spec.size() || fs::file_size(file)>max_file_limit-24-bytes-spec.size())throw std::runtime_error("speculative snapshot exceeds file limit");
 if(bytes && !disk_admit(bytes,fs::space(file.parent_path()).available))throw std::runtime_error("draft append would cross disk reserve");
 std::ofstream out(file,std::ios::binary|std::ios::app);if(!out)throw std::runtime_error("cannot append speculative state");
 const uint32_t magic=draft_magic,version=draft_stream_version;const uint64_t n_spec=spec.size();
 out.write(reinterpret_cast<const char*>(&magic),4);out.write(reinterpret_cast<const char*>(&version),4);out.write(reinterpret_cast<const char*>(&bytes),8);
 if(bytes){std::ifstream in(draft,std::ios::binary);copy_range(in,out,bytes);}
 out.write(reinterpret_cast<const char*>(&n_spec),8);if(n_spec)out.write(reinterpret_cast<const char*>(spec.data()),std::streamsize(n_spec));out.flush();if(!out)throw std::runtime_error("incomplete speculative appendix");return size_t(24+bytes+n_spec);
}
struct draft_appendix {std::unique_ptr<draft_file> native;std::vector<uint8_t> spec;size_t bytes=0;};
inline draft_appendix read_draft_file(const fs::path &file,size_t offset) {
 draft_appendix result;const uint64_t size=fs::file_size(file);if(size>max_file_limit || offset>size)throw std::runtime_error("draft appendix offset/file exceeds limit");if(offset==size)return result;
 std::ifstream in(file,std::ios::binary);in.seekg(std::streamoff(offset));uint32_t magic=0,version=0;uint64_t bytes=0,n_spec=0;
 in.read(reinterpret_cast<char*>(&magic),4);in.read(reinterpret_cast<char*>(&version),4);in.read(reinterpret_cast<char*>(&bytes),8);
 if(!in || magic!=draft_magic || version!=draft_stream_version || size-offset<24 || bytes>size-offset-24 || bytes>max_file_limit)throw std::runtime_error("invalid streamed draft appendix");
 if(bytes && !disk_admit(bytes,fs::space(file.parent_path()).available))throw std::runtime_error("draft extraction would cross disk reserve");
 if(bytes){result.native=std::make_unique<draft_file>(file);std::ofstream out(result.native->path,std::ios::binary|std::ios::trunc);copy_range(in,out,bytes);out.flush();if(!out)throw std::runtime_error("incomplete extracted draft state");}
 in.read(reinterpret_cast<char*>(&n_spec),8);if(!in || n_spec>max_spec_state || n_spec!=size-offset-24-bytes)throw std::runtime_error("invalid speculative state length");
 result.spec.resize(size_t(n_spec));if(n_spec)in.read(reinterpret_cast<char*>(result.spec.data()),std::streamsize(n_spec));if(!in)throw std::runtime_error("truncated speculative state");result.bytes=size_t(24+bytes+n_spec);return result;
}

inline std::string module_path(const std::string & name) {
#if defined(_WIN32)
 std::wstring w(name.begin(),name.end());HMODULE m=name=="llama-server.exe"?nullptr:GetModuleHandleW(w.c_str());if(!m && name!="llama-server.exe")throw std::runtime_error("identity module is not loaded");
 std::array<wchar_t,32768> b{};const auto n=GetModuleFileNameW(m,b.data(),DWORD(b.size()));if(!n || n>=b.size())throw std::runtime_error("module path unavailable");return fs::path(std::wstring(b.data(),n)).u8string();
#else
 (void)name;throw std::runtime_error("native SSD policy is Windows-only");
#endif
}
inline bool allowed_model(const std::string & id) {
 static const std::set<std::string> a={
  "glm-4-9b-chat-1m-Q4_K_M.gguf","glm-4-9b-chat-1m.i1-Q4_K_S.gguf",
  "Huihui-Qwythos-9B-Claude-Mythos-5-1M-abliterated-Q4_K.gguf",
  "PINQWEN-3.5-9B-1M-BF16.i1-Q4_K_S.gguf","Qwen2.5-7B-Instruct-1M-Q4_K_S.gguf",
  "Qwythos-9B-Claude-Mythos-5-1M-heretic-abliterated.i1-Q4_K_S.gguf","Qwythos-9B-Claude-Mythos-5-1M-Q4_K_M.gguf"};return a.count(id)!=0;
}
inline bool valid_policy_model_id(const std::string &id) {
 if(id.empty() || id.size()>1024 || id=="." || id=="..")return false;
 size_t segment_start=0;
 for(size_t i=0;i<id.size();++i){
  const auto c=static_cast<unsigned char>(id[i]);
  if(c=='/'){
   const auto segment=id.substr(segment_start,i-segment_start);
   if(segment.empty() || segment=="." || segment=="..")return false;
   segment_start=i+1;continue;
  }
  if(c<0x20 || c==0x7f || c=='\\' || c==':' || c=='<' || c=='>' || c=='"' || c=='|' || c=='?' || c=='*')return false;
 }
 const auto tail=id.substr(segment_start);
 if(tail.empty() || tail=="." || tail=="..")return false;
 return true;
}
inline bool valid_policy_entries(const json &root,std::set<std::string> *out=nullptr) {
 try {
  const auto schema=root.at("schema").get<uint64_t>();
  if(schema!=3 && schema!=policy_schema)return false;
  const auto &entries=root.at("entries");if(!entries.is_array())return false;
  const auto count=entries.size();if((schema==3 && count!=6 && count!=7) || (schema==policy_schema && count>max_policy_entries))return false;
  std::set<std::string> ids;
  for(const auto &entry:entries) {
   const auto id=entry.at("model_id").get<std::string>();
   if((schema==3?!allowed_model(id):!valid_policy_model_id(id)) || !ids.insert(id).second || entry.at("identity").at("model_id")!=id || !hex64(entry.at("fingerprint").get<std::string>()))return false;
  }
  if(schema==3 && ids.size()==6 && ids.count("glm-4-9b-chat-1m-Q4_K_M.gguf"))return false;
  if(out)*out=std::move(ids);return true;
 }catch(...){return false;}
}
inline bool allowed_kind(const std::string &k) {
 if(k=="setup" || k=="turn" || k=="tools_append")return true;
 if(k.rfind("rolling_",0)==0)return hex64(k.substr(8));
 if(k.rfind("checkpoint_",0)!=0)return false;
 const auto n=k.substr(11);if(n.empty() || n.find_first_not_of("0123456789")!=std::string::npos)return false;
 try{const auto v=std::stoull(n);return v>=4096 && v<=9*4096 && v%4096==0;}catch(...){return false;}
}
// A separate durable generation for each model/conversation. The namespace is
// only a lookup hint; restore still validates the actual causal token prefix.
// Never infer identity from prompt text: clients without a stable conversation
// ID, a stable chat identity can create the first rolling checkpoint as soon
// as the first user request arrives. Never infer identity from prompt text.
template<class Json> inline std::string rolling_kind(const Json &request,const std::string &chat_id={}) {
 if(!request.contains("messages") || !request.at("messages").is_array())return {};
 bool have_user=false;
 for(const auto &message:request.at("messages")) {
  if(!message.is_object())continue;
  const auto role=message.value("role",std::string());
  if(role=="system" || role=="developer") {
   if(message.contains("content") && message.at("content").is_string()) {
    std::string content=message.at("content").template get<std::string>();
    std::transform(content.begin(),content.end(),content.begin(),[](unsigned char c){return char(std::tolower(c));});
    if(content.find("generate a chat title")!=std::string::npos || content.find("generate a title for this conversation")!=std::string::npos)return {};
   }
  }
  if(role=="user")have_user=true;
 }
 if(!have_user)return {};
 std::string identity;
 if(!chat_id.empty() && chat_id.size()<=1024)identity="chat-id:"+chat_id;
 if(identity.empty() && request.contains("metadata") && request.at("metadata").is_object()) {
  const auto &meta=request.at("metadata");
  for(const auto *key:{"cache_chat_id","chat_id","conversation_id"}) {
   if(meta.contains(key) && meta.at(key).is_string()) {
    const auto value=meta.at(key).template get<std::string>();
    if(!value.empty() && value.size()<=1024){identity="chat-id:"+value;break;}
   }
  }
 }
 if(identity.empty())return {};
 // Without a stable chat identity, only exact ordinary prompt-prefix reuse is available.
 return "rolling_"+digest(identity);
}
inline json read_json(const fs::path & p,size_t cap=1024*1024) { if(fs::file_size(p)>cap)throw std::runtime_error("JSON exceeds limit");std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("JSON unavailable");json j;f>>j;return j; }
class lock {
#if defined(_WIN32)
 HANDLE h=INVALID_HANDLE_VALUE;
#endif
public:
 explicit lock(const fs::path & p) {
#if defined(_WIN32)
 h=CreateFileW(p.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
#else
 (void)p;
#endif
 }
 lock(const lock &)=delete;lock &operator=(const lock &)=delete;
 ~lock(){
#if defined(_WIN32)
 if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
#endif
 }
 explicit operator bool() const {
#if defined(_WIN32)
 return h!=INVALID_HANDLE_VALUE;
#else
 return false;
#endif
 }
};
inline void flush_file(const fs::path & p) {
#if defined(_WIN32)
 HANDLE h=CreateFileW(p.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE_VALUE)throw std::runtime_error("cannot flush cache");const bool ok=FlushFileBuffers(h)!=0;CloseHandle(h);if(!ok)throw std::runtime_error("cache flush failed");
#else
 (void)p;throw std::runtime_error("native SSD policy is Windows-only");
#endif
}
inline void replace(const fs::path & from,const fs::path & to) {
#if defined(_WIN32)
 if(!MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("cache publish failed");
#else
 (void)from;(void)to;throw std::runtime_error("native SSD policy is Windows-only");
#endif
}
struct policy {
 bool enabled=false;bool capture_pending=false;
 fs::path dir,state,manifest;std::string model_id,fingerprint,model_slot,kind="setup",prefix_hash,last_capture,last_tool_hash;
 std::shared_ptr<const auxiliary_inputs> auxiliary;
 json identity;uint64_t max_model=max_model_limit,max_file=max_file_limit;
 double last_export_ms=0,last_hash_ms=0,last_prior_validation_ms=0,last_commit_ms=0;
 void disable(){enabled=false;capture_pending=false;}
 static void verify_file(json & expected,const std::string & actual,bool header) {
  const auto got=facts(actual);for(const auto *k:{"path","size","mtime"})if(expected.at(k)!=got.at(k))throw std::runtime_error(std::string("identity mismatch: ")+k);
  if(header){const auto n=expected.at("header_bytes").get<uint64_t>();if(n<24 || n>64ull*1024*1024 || n>got.at("size").get<uint64_t>())throw std::runtime_error("GGUF header limit");std::ifstream f(fs::u8path(actual),std::ios::binary);char magic[4]{};f.read(magic,4);if(std::string(magic,4)!="GGUF" || sha_file(fs::u8path(actual),n)!=expected.at("header_sha256"))throw std::runtime_error("GGUF header mismatch");}
 }
 bool configure(const std::string & path,const std::string & model,const std::string & mmproj,const json & config,const json & templates,std::string & reason,const std::function<std::string(const std::string&)> & resolve_module=module_path,const std::shared_ptr<const auxiliary_inputs> &actual_auxiliary={}) {
   // SSD prompt reuse is a required runtime feature. The legacy
   // MSTY_AUTO_SSD_CACHE_DISABLED variable is intentionally ignored so an
   // application setting cannot silently turn capture/restore off.
   disable();auxiliary=actual_auxiliary;try {
   const auto policy_path=canonical(path);const auto root=read_json(fs::u8path(policy_path));
   max_file=root.at("max_file_bytes").get<uint64_t>();
    if(!valid_policy_entries(root) || root.at("prefix_mode")!=prefix_mode || max_file==0 || max_file>max_file_limit || !valid_policy_ram_reserve(root.at("reserve_ram_bytes").get<uint64_t>()))throw std::runtime_error("policy schema/limits/count");
   dir=fs::u8path(canonical(cache_io_path(fs::u8path(root.at("cache_dir").get<std::string>())).u8string()));if(!fs::is_directory(dir))throw std::runtime_error("cache directory unavailable");
   std::set<std::string> ids;const json *entry=nullptr;
   for(const auto &e:root.at("entries")){const auto id=e.at("model_id").get<std::string>();ids.insert(id);if(e.at("identity").at("model").at("path")==canonical(model)){entry=&e;model_id=id;}}
   if(!entry){
    if(root.at("schema")!=policy_schema)throw std::runtime_error("model not admitted");
    const auto canonical_model=canonical(model);
    auto model_facts=facts(canonical_model);
    const auto header_bytes=std::min<uint64_t>(64ull*1024*1024,model_facts.at("size").get<uint64_t>());
    if(header_bytes<24)throw std::runtime_error("GGUF header limit");
    {std::ifstream mf(fs::u8path(canonical_model),std::ios::binary);char magic[4]{};mf.read(magic,4);if(std::string(magic,4)!="GGUF")throw std::runtime_error("invalid GGUF header");}
    model_facts["header_bytes"]=header_bytes;model_facts["header_sha256"]=sha_file(fs::u8path(canonical_model),header_bytes);
    json mm_facts=nullptr;
    if(!mmproj.empty()){
     const auto canonical_mm=canonical(mmproj);mm_facts=facts(canonical_mm);
     const auto mm_hdr=std::min<uint64_t>(64ull*1024*1024,mm_facts.at("size").get<uint64_t>());
     if(mm_hdr<24)throw std::runtime_error("GGUF header limit");
     {std::ifstream pf(fs::u8path(canonical_mm),std::ios::binary);char magic[4]{};pf.read(magic,4);if(std::string(magic,4)!="GGUF")throw std::runtime_error("invalid GGUF projector header");}
     mm_facts["header_bytes"]=mm_hdr;mm_facts["header_sha256"]=sha_file(fs::u8path(canonical_mm),mm_hdr);
    }
    json runtime_files=json::array(),env_json=json::object();
    static const std::set<std::string> allowed_env={"GGML_CUDA_ENABLE_UNIFIED_MEMORY","GGML_CUDA_NO_PINNED","GGML_KVARN_RDNA2_WINDOW","GGML_KVARN_RDNA2_WINDOW_DECODE","HIP_VISIBLE_DEVICES","HSA_OVERRIDE_GFX_VERSION","LLAMA_ARG_CONTEXT_SHIFT","LLAMA_QWEN2_K_CENTER_PREFIX","ROCBLAS_USE_HIPBLASLT"};
    if(!root.at("entries").empty()){
     const auto &ref_identity=root.at("entries").at(0).at("identity");
     runtime_files=ref_identity.at("runtime_files");
     for(const auto &kv:ref_identity.at("env").items()){const auto &key=kv.key();if(allowed_env.count(key)==0)throw std::runtime_error("unsupported identity environment key");const char *v=std::getenv(key.c_str());env_json[key]=v?v:"";}
    }else{
     for(const auto *n:{"llama-server.exe","llama-server-impl.dll","llama-common.dll","llama.dll","ggml-hip.dll"}){auto f=facts(resolve_module(n));f["name"]=n;f["sha256"]=sha_file(fs::u8path(f.at("path").get<std::string>()));runtime_files.push_back(std::move(f));}
     for(const auto &key:allowed_env){const char *v=std::getenv(key.c_str());env_json[key]=v?v:"";}
    }
    model_id="unlisted-"+digest(canonical_model).substr(0,16)+".gguf";
    identity={{"model_id",model_id},{"model",model_facts},{"mmproj",mm_facts},{"runtime_files",runtime_files},{"config",config},{"env",env_json},{"prefix_mode",prefix_mode}};
    bind_auxiliary(identity,auxiliary,false);
    fingerprint=digest(identity.dump());
    max_model=root.value("max_model_bytes",max_model_limit);
   }else{
    identity=entry->at("identity");if(identity.at("model_id")!=model_id)throw std::runtime_error("model id mismatch");fingerprint=entry->at("fingerprint").get<std::string>();if(!hex64(fingerprint) || digest(identity.dump())!=fingerprint || identity.at("prefix_mode")!=prefix_mode)throw std::runtime_error("identity fingerprint mismatch");
    // Legacy max_total_bytes is deliberately ignored: models never share a
    // logical allowance. Keep every generation, including orphans, model-local.
    max_model=entry->value("max_model_bytes",root.value("max_model_bytes",max_model_limit));
    bind_auxiliary(identity,auxiliary,true);
    verify_file(identity.at("model"),model,true);
    if(mmproj.empty()){if(!identity.at("mmproj").is_null())throw std::runtime_error("projector mismatch");}else verify_file(identity.at("mmproj"),mmproj,true);
    for(const auto&v:identity.at("config").items())if(!config.contains(v.key()) || config.at(v.key())!=v.value())throw std::runtime_error("config mismatch: "+v.key()+" expected="+v.value().dump()+" actual="+(config.contains(v.key())?config.at(v.key()).dump():"missing"));if(identity.at("config").size()!=config.size())throw std::runtime_error("config key count mismatch");(void)templates; // Soft content signatures are validated by exact token prefix, not policy invalidation.
   }
   if(max_model==0 || max_model>max_model_limit)throw std::runtime_error("per-model cache limit");
   std::set<std::string> modules;
   for(auto &f:identity.at("runtime_files")){const auto name=f.at("name").get<std::string>();if(!modules.insert(name).second)throw std::runtime_error("duplicate runtime module");verify_file(f,resolve_module(name),false);if(sha_file(fs::u8path(f.at("path").get<std::string>()))!=f.at("sha256"))throw std::runtime_error("runtime module hash mismatch");}
   for(const auto *n:{"llama-server.exe","llama-server-impl.dll","llama-common.dll","llama.dll","ggml-hip.dll"})if(!modules.count(n))throw std::runtime_error("missing runtime identity");
   for(const auto &kv:identity.at("env").items()){const auto &key=kv.key();if(std::set<std::string>{"GGML_CUDA_ENABLE_UNIFIED_MEMORY","GGML_CUDA_NO_PINNED","GGML_KVARN_RDNA2_WINDOW","GGML_KVARN_RDNA2_WINDOW_DECODE","HIP_VISIBLE_DEVICES","HSA_OVERRIDE_GFX_VERSION","LLAMA_ARG_CONTEXT_SHIFT","LLAMA_QWEN2_K_CENTER_PREFIX","ROCBLAS_USE_HIPBLASLT"}.count(key)==0)throw std::runtime_error("unsupported identity environment key");const char *v=std::getenv(key.c_str());if(kv.value()!=(v?v:""))throw std::runtime_error("runtime environment mismatch");}
   dir=cache_io_path(dir/"models"/digest(model_id));fs::create_directories(dir);
   if(entry && entry->contains("cache_dir") && canonical(cache_io_path(fs::u8path(entry->at("cache_dir").get<std::string>())).u8string())!=canonical(dir.u8string()))throw std::runtime_error("per-model cache namespace mismatch");
   select_kind("setup");enabled=true;reason="enabled";return true;
  }catch(const std::exception &e){reason=e.what();return false;}
 }
 void select_kind(const std::string &k) {
  if(!allowed_kind(k))throw std::runtime_error("invalid cache kind");kind=k;model_slot=digest(model_id+":"+kind);manifest=dir/("auto-v3-"+model_slot+".json");state.clear();
  try{const auto old=read_json(manifest);const auto h=old.at("state_sha256").get<std::string>();const std::string n="auto-v3-"+model_slot+"-"+h+".bin";if(hex64(h) && old.at("model_id")==model_id && old.at("kind")==kind && old.at("state_file")==n)state=dir/n;}catch(...){}
 }
 bool cached_metadata(json &meta,std::string &reason,const std::string &tools="") {
  (void)tools; // Soft signature: unchanged causal prefixes remain reusable after tool edits.
  try{if(auxiliary)auxiliary->validate();meta=read_json(manifest);const auto h=meta.at("state_sha256").get<std::string>();const std::string name="auto-v3-"+model_slot+"-"+h+".bin";if(!hex64(h) || meta.at("model_id")!=model_id || meta.at("state_file")!=name)throw std::runtime_error("snapshot generation name mismatch");const auto owned=dir/name;const auto bytes=fs::file_size(owned);if(meta.at("schema")!=3 || meta.at("prefix_mode")!=prefix_mode || meta.at("kind")!=kind || meta.at("fingerprint")!=fingerprint || meta.at("tokens").get<uint64_t>()==0 || meta.at("tokens").get<uint64_t>()>max_prefix_count || meta.at("state_bytes")!=bytes || bytes>max_file)throw std::runtime_error("snapshot header mismatch");const auto refusal=admission_detail(bytes,available_ram(),process_ram());if(!refusal.empty())throw std::runtime_error(refusal);if(sha_file(owned)!=h)throw std::runtime_error("snapshot hash mismatch");state=owned;return true;}catch(const std::exception&e){reason=e.what();return false;}
 }
 bool budget_model(uint64_t newbytes) const {
  uint64_t total=0;for(const auto &f:fs::directory_iterator(dir)){const auto n=f.path().filename().u8string();if(n.rfind("auto-v3-",0)==0 && f.path().extension()==".bin" && f.path()!=state){const auto size=f.file_size();if(size>max_model-total)return false;total+=size;}}return newbytes<=max_model-total;
 }
 template<class Save> bool publish(uint64_t estimated,const std::string &prefix,size_t tokens,const std::string &tools,Save save,std::string &reason) {
  last_export_ms=last_hash_ms=last_prior_validation_ms=last_commit_ms=0;
  struct phase_timer {
   double &elapsed;std::chrono::steady_clock::time_point started=std::chrono::steady_clock::now();
   ~phase_timer(){elapsed+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();}
  };
  try{if(auxiliary)auxiliary->validate();}catch(const std::exception&e){reason=e.what();disable();return false;}
  if(!enabled || tokens==0 || tokens>max_prefix_count || !hex64(prefix) || !hex64(tools)){reason="save metadata refused";return false;}
  if(estimated>max_file){reason="snapshot exceeds this policy's per-file limit";return false;}
  if(const auto refusal=admission_detail(estimated,available_ram(),process_ram());!refusal.empty()){reason=refusal;return false;}
  lock owned(dir/"auto-v3.lock");if(!owned){reason="cache I/O busy";return false;}
  // Auxiliary requests (for example title generation without tools) must not
  // evict a larger complete setup belonging to the user's full tool schema.
  // Inspect the committed manifest while holding the publication lock: a
  // policy object's in-memory state may still refer to an older generation.
  if(kind=="setup" || kind.rfind("rolling_",0)==0) {
   // Only a smaller, different-tool-schema request can trigger retention.
   // Ordinary growing/same-schema saves need not hash the old full payload.
   try {
    const auto header=read_json(manifest);
    if(header.at("schema")==3 && header.at("model_id")==model_id && header.at("kind")==kind &&
       header.at("fingerprint")==fingerprint && header.at("prefix_mode")==prefix_mode &&
       header.at("tokens").get<uint64_t>()>tokens && header.at("tool_schema_sha256")!=tools) {
     json committed;std::string ignored;
     bool valid=false;{phase_timer timer{last_prior_validation_ms};valid=cached_metadata(committed,ignored);}
     if(valid) {
      reason="retained larger complete setup; smaller different-tool-schema request was not published";
      return false;
     }
    }
   }catch(const std::exception &){} // Missing/corrupt generations cannot block a valid replacement.
  }
  const auto tmp=dir/"auto-v3.pending.bin";const auto meta_tmp=dir/"auto-v3.pending.json";
  const auto previous=state;fs::path generation;bool published=false,created=false;
  try{
   if(!budget_model(estimated))throw std::runtime_error("per-model cache budget refused");
   if(!disk_admit(estimated,fs::space(dir).available))throw std::runtime_error("SSD free-space reserve refused: atomic snapshot staging must leave at least 20 GB free");
   std::error_code stale;fs::remove(tmp,stale);if(stale)throw std::runtime_error("pending cache cannot be replaced");fs::remove(meta_tmp,stale);if(stale)throw std::runtime_error("pending metadata cannot be replaced");
   uint64_t wrote=0;{phase_timer timer{last_export_ms};wrote=save(tmp);}if(wrote==0 || !fs::exists(tmp))throw std::runtime_error("native save failed");const uint64_t bytes=fs::file_size(tmp);
   if(!saved_size_matches(wrote,bytes,estimated))throw std::runtime_error("saved size mismatch: wrote="+std::to_string(wrote)+" bytes="+std::to_string(bytes)+" estimate="+std::to_string(estimated));
   {phase_timer timer{last_commit_ms};flush_file(tmp);}
   // The payload is already written/accounted. Keep the operation reserve,
   // rather than charging that same payload again against available memory.
   const auto free_after_save=available_ram();if(!post_save_admit(free_after_save,process_ram()))throw std::runtime_error("post-save RAM reserve refused: available="+std::to_string(free_after_save)+" required="+std::to_string(ram_reserve));
   if(fs::space(dir).available<disk_reserve+disk_commit_margin)throw std::runtime_error("post-save SSD free-space reserve refused: previous snapshots preserved");
   std::string h;{phase_timer timer{last_hash_ms};h=sha_file(tmp);}const std::string name="auto-v3-"+model_slot+"-"+h+".bin";generation=dir/name;
   const json meta={{"schema",3},{"prefix_mode",prefix_mode},{"kind",kind},{"model_id",model_id},{"fingerprint",fingerprint},{"tokens",tokens},{"tool_schema_sha256",tools},{"prefix_sha256",prefix},{"state_file",name},{"state_bytes",bytes},{"state_sha256",h}};
   bool same_generation=false;if(fs::exists(generation)){phase_timer timer{last_hash_ms};same_generation=sha_file(generation)==h;}
   {
   phase_timer timer{last_commit_ms};
   {std::ofstream f(meta_tmp,std::ios::binary|std::ios::trunc);f<<meta.dump();f.flush();if(!f)throw std::runtime_error("metadata write failed");}flush_file(meta_tmp);
   if(same_generation){fs::remove(tmp);}else{replace(tmp,generation);created=true;}
   replace(meta_tmp,manifest);published=true;state=generation;last_capture=prefix;last_tool_hash=tools;
   // Only an exact same-model generation from its prior manifest is eligible for cleanup.
   if(!previous.empty() && previous!=generation && previous.parent_path()==dir){const auto n=previous.filename().u8string();const auto prefix_name="auto-v3-"+model_slot+"-";if(n.rfind(prefix_name,0)==0 && n.size()==prefix_name.size()+64+4 && n.substr(n.size()-4)==".bin" && hex64(n.substr(prefix_name.size(),64))){std::error_code ec;fs::remove(previous,ec);}}
   }
   reason="saved";return true;
  }catch(const std::exception&e){std::error_code ec;fs::remove(tmp,ec);fs::remove(meta_tmp,ec);if(!published && created && !generation.empty() && generation!=previous)fs::remove(generation,ec);reason=e.what();return false;}
 }

};
} // namespace server_auto_ssd
