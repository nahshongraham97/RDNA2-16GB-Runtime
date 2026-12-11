// D-fixture CPU archive I/O tests. No installed application DBs, models or GPU.
#include "server-memory-archive.h"
#include "llama-storage-workspace.h"
#include "hash/hash.h"
#include "miniz.h"
#include "sqlite3.h"
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
namespace fs=std::filesystem;
using server_memory_archive::json;
static unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::fprintf(stderr,"line%d: %s\n",__LINE__,#x);throw std::runtime_error("check failed");}}while(0)
struct database {
    sqlite3 * value=nullptr;
    explicit database(const fs::path & p){if(sqlite3_open(p.u8string().c_str(),&value)!=SQLITE_OK)throw std::runtime_error("fixture DB open");}
    ~database(){if(value)sqlite3_close(value);}
    void exec(const char * sql){char * error=nullptr;int c=sqlite3_exec(value,sql,nullptr,nullptr,&error);std::string e=error?error:"";sqlite3_free(error);if(c!=SQLITE_OK)throw std::runtime_error("fixture SQL: "+e);}
    int64_t number(const char * sql){sqlite3_stmt * q=nullptr;CHECK(sqlite3_prepare_v2(value,sql,-1,&q,nullptr)==SQLITE_OK);CHECK(sqlite3_step(q)==SQLITE_ROW);auto n=sqlite3_column_int64(q,0);sqlite3_finalize(q);return n;}
};
struct blob_record {std::string hash,relative,metadata;uint64_t raw=0,physical=0;int64_t format=0;};
static blob_record record(database & db,const std::string & source) {
    sqlite3_stmt * q=nullptr;CHECK(sqlite3_prepare_v2(db.value,"SELECT b.sha256,b.relative_path,b.raw_bytes,b.compressed_bytes,b.storage_format,b.storage_metadata FROM events e JOIN blobs b ON b.sha256=e.blob_sha256 WHERE e.source_id=?1",-1,&q,nullptr)==SQLITE_OK);
    sqlite3_bind_text(q,1,source.c_str(),-1,SQLITE_TRANSIENT);CHECK(sqlite3_step(q)==SQLITE_ROW);
    blob_record b;b.hash=reinterpret_cast<const char *>(sqlite3_column_text(q,0));b.relative=reinterpret_cast<const char *>(sqlite3_column_text(q,1));b.raw=static_cast<uint64_t>(sqlite3_column_int64(q,2));b.physical=static_cast<uint64_t>(sqlite3_column_int64(q,3));b.format=sqlite3_column_int64(q,4);b.metadata=reinterpret_cast<const char *>(sqlite3_column_text(q,5));sqlite3_finalize(q);return b;
}
static void metadata(database & db,const std::string & hash,const std::string & text,int64_t format=1) {
    sqlite3_stmt * q=nullptr;CHECK(sqlite3_prepare_v2(db.value,"UPDATE blobs SET storage_metadata=?1,storage_format=?2 WHERE sha256=?3",-1,&q,nullptr)==SQLITE_OK);
    sqlite3_bind_text(q,1,text.c_str(),-1,SQLITE_TRANSIENT);sqlite3_bind_int64(q,2,format);sqlite3_bind_text(q,3,hash.c_str(),-1,SQLITE_TRANSIENT);CHECK(sqlite3_step(q)==SQLITE_DONE);sqlite3_finalize(q);
}
static std::string noisy(size_t size) {
    std::string out(size,'x');uint32_t value=0x641beef;
    for(char & c:out){value^=value<<13;value^=value>>17;value^=value<<5;c=static_cast<char>(' '+value%95);}
    return out;
}
static void refused_without_payload_change(server_memory_archive::archive & archive,
        const server_memory_archive::identity & id,const std::string & source) {
    std::string error;json result={{"sentinel","unchanged"}};const auto before=result.dump();
    CHECK(!archive.get_json(id,"main",source,result,error));CHECK(!error.empty());CHECK(result.dump()==before);
}
static void legacy_fixture(const fs::path & root) {
    const server_memory_archive::identity id{"legacy-profile","legacy-chat","main"};
    const std::string profile_hash=hash_sha256_hex(id.profile_id.data(),id.profile_id.size());const auto profile=root/profile_hash;
    fs::create_directories(profile);const json message={{"role","user"},{"content","Existing legacy deflate content remains ordinary raw SHA."}};
    const std::string raw=message.dump(),hash=hash_sha256_hex(raw.data(),raw.size());
    const auto relative=fs::path("blobs")/hash.substr(0,2)/(hash+".deflate");fs::create_directories((profile/relative).parent_path());
    std::array<unsigned char,4096> compressed{};mz_ulong bytes=compressed.size();CHECK(mz_compress2(compressed.data(),&bytes,reinterpret_cast<const unsigned char *>(raw.data()),static_cast<mz_ulong>(raw.size()),MZ_BEST_SPEED)==MZ_OK);
    {std::ofstream out(profile/relative,std::ios::binary);out.write(reinterpret_cast<const char *>(compressed.data()),bytes);CHECK(bool(out));}
    const std::string source="legacy-source-id-preserved";
    {
        database db(profile/"archive.sqlite");
        db.exec("CREATE TABLE blobs(sha256 TEXT PRIMARY KEY,relative_path TEXT NOT NULL,raw_bytes INTEGER NOT NULL,compressed_bytes INTEGER NOT NULL);CREATE TABLE branches(conversation_id TEXT NOT NULL,branch_id TEXT NOT NULL,parent_branch_id TEXT,fork_seq INTEGER NOT NULL DEFAULT 0,created_ms INTEGER NOT NULL,last_active_ms INTEGER NOT NULL DEFAULT 0,PRIMARY KEY(conversation_id,branch_id));");
        // Use explicit source IDs/links from the legacy journal, not an imported
        // new-format blob or an automatic rewrite of an existing generation.
        db.exec("CREATE TABLE events(source_id TEXT PRIMARY KEY,payload_sha256 TEXT NOT NULL,blob_sha256 TEXT NOT NULL,role TEXT NOT NULL,kind TEXT NOT NULL,status TEXT NOT NULL,text TEXT NOT NULL,created_ms INTEGER NOT NULL,payload_schema_version INTEGER NOT NULL DEFAULT 1);CREATE TABLE branch_events(conversation_id TEXT NOT NULL,branch_id TEXT NOT NULL,seq INTEGER NOT NULL,source_id TEXT NOT NULL,PRIMARY KEY(conversation_id,branch_id,seq));INSERT INTO branches VALUES('legacy-chat','main',NULL,0,0,0);");
        sqlite3_stmt * q=nullptr;CHECK(sqlite3_prepare_v2(db.value,"INSERT INTO blobs VALUES(?1,?2,?3,?4)",-1,&q,nullptr)==SQLITE_OK);sqlite3_bind_text(q,1,hash.c_str(),-1,SQLITE_TRANSIENT);const auto rel=relative.generic_u8string();sqlite3_bind_text(q,2,rel.c_str(),-1,SQLITE_TRANSIENT);sqlite3_bind_int64(q,3,raw.size());sqlite3_bind_int64(q,4,bytes);CHECK(sqlite3_step(q)==SQLITE_DONE);sqlite3_finalize(q);
        CHECK(sqlite3_prepare_v2(db.value,"INSERT INTO events VALUES(?1,?2,?2,'user','message','unknown','legacy searchable',0,1)",-1,&q,nullptr)==SQLITE_OK);sqlite3_bind_text(q,1,source.c_str(),-1,SQLITE_TRANSIENT);sqlite3_bind_text(q,2,hash.c_str(),-1,SQLITE_TRANSIENT);CHECK(sqlite3_step(q)==SQLITE_DONE);sqlite3_finalize(q);
        db.exec("INSERT INTO branch_events VALUES('legacy-chat','main',0,'legacy-source-id-preserved');");
    }
    const auto before_size=fs::file_size(profile/relative);const auto before_time=fs::last_write_time(profile/relative);
    server_memory_archive::archive archive(root,8*1024*1024,0);json restored;std::string error;
    CHECK(archive.get_json(id,"main",source,restored,error));CHECK(restored.dump()==raw);CHECK(error.empty());
    CHECK(fs::file_size(profile/relative)==before_size);CHECK(fs::last_write_time(profile/relative)==before_time);
    database db(profile/"archive.sqlite");const auto b=record(db,source);CHECK(b.format==0);CHECK(b.metadata.empty());CHECK(b.hash==hash);CHECK(b.relative==relative.generic_u8string());
}
int main() {
#if !defined(_WIN32)
    std::puts("Native CNG storage engine qualification is Windows-only");return 77;
#else
    const auto cwd=fs::absolute(fs::current_path());if(cwd.root_name()!=L"D:"){std::fputs("Test fixture must be on D:\n",stderr);return 1;}
    const auto root=cwd/("archive-storage-fixture-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    bool owned=false;
    try {
        CHECK(root.parent_path()==cwd);CHECK(!fs::exists(root));
        CHECK(fs::create_directory(root));owned=true;
        const server_memory_archive::identity id{"stream-profile","stream-chat","main"};
        server_memory_archive::archive archive(root,32*1024*1024,0);
        const json message={{"role","user"},{"content","Small committed archive entry."}};
        const json tool={{"role","tool"},{"tool_call_id","fixture-call"},{"content",noisy(2*1024*1024)}};
        auto capture=archive.capture_messages(id,json::array({message,tool}));CHECK(capture.error.empty());CHECK(capture.source_ids.size()==2);
        const auto profile=root/hash_sha256_hex(id.profile_id.data(),id.profile_id.size());
        database db(profile/"archive.sqlite");const auto small=record(db,capture.source_ids[0]);const auto large=record(db,capture.source_ids[1]);
        CHECK(small.format==1);CHECK(large.format==1);CHECK(!small.metadata.empty());CHECK(!large.metadata.empty());
        CHECK(small.hash==hash_sha256_hex(message.dump().data(),message.dump().size()));
        CHECK(small.physical==fs::file_size(profile/fs::u8path(small.relative)));CHECK(small.physical<1024*1024);
        const auto descriptor=json::parse(large.metadata);CHECK(descriptor.at("root").get<std::string>()!=large.hash);
        json out;std::string error;CHECK(archive.get_json(id,"main",capture.source_ids[1],out,error));CHECK(out.dump()==tool.dump());
        auto other=id;other.conversation_id="another-chat";auto duplicate=archive.capture_messages(other,json::array({message,tool}));CHECK(duplicate.error.empty());CHECK(duplicate.source_ids.size()==2);CHECK(duplicate.source_ids[0]!=capture.source_ids[0]);CHECK(db.number("SELECT COUNT(*)FROM blobs")==2);
        const auto copied=record(db,duplicate.source_ids[1]);CHECK(copied.relative==large.relative);CHECK(copied.metadata==large.metadata);
        // Trusted descriptor tampering, including narrowing-wrap version values.
        for(const char * field:{"root","format","alignment_bytes","logical_bytes"}) {
            auto bad=descriptor;
            if(std::string(field)=="root"){auto hash=bad.at("root").get<std::string>();hash[0]=hash[0]=='0'?'1':'0';bad["root"]=hash;}
            else if(std::string(field)=="format")bad[field]=uint64_t(4294967297ull);
            else if(std::string(field)=="alignment_bytes")bad[field]=uint64_t(4294971392ull);
            else bad[field]=descriptor.at(field).get<uint64_t>()+1;
            metadata(db,large.hash,bad.dump());refused_without_payload_change(archive,id,capture.source_ids[1]);metadata(db,large.hash,large.metadata);
        }
        metadata(db,large.hash,large.metadata,4294967297ll);refused_without_payload_change(archive,id,capture.source_ids[1]);metadata(db,large.hash,large.metadata);
        CHECK(archive.get_json(id,"main",capture.source_ids[1],out,error));CHECK(out.dump()==tool.dump());
        // Actual payload/frame corruption must fail before returning JSON.
        const auto file=profile/fs::u8path(large.relative);char original=0;
        {std::fstream f(file,std::ios::binary|std::ios::in|std::ios::out);CHECK(bool(f));f.read(&original,1);char changed=original^0x5a;f.seekp(0);f.write(&changed,1);}
        refused_without_payload_change(archive,id,capture.source_ids[1]);
        {std::fstream f(file,std::ios::binary|std::ios::in|std::ios::out);f.write(&original,1);CHECK(bool(f));}
        CHECK(archive.get_json(id,"main",capture.source_ids[1],out,error));CHECK(out.dump()==tool.dump());
        // Workspace admission failure cannot publish a journal row or damage
        // older evidence. This reserves tickets; it does not allocate192MiB.
        const auto events_before=db.number("SELECT COUNT(*)FROM events");
        {
            auto & workspace=llama_storage::shared_workspace();const auto stats=workspace.snapshot();auto full=workspace.try_acquire(stats.limit_bytes-stats.reserved_bytes);CHECK(bool(full));
            std::string source;error.clear();CHECK(!archive.append_event(id,"main","tool","message","success",json({{"content","Must not publish under workspace refusal"}}),source,error));CHECK(!error.empty());
        }
        CHECK(db.number("SELECT COUNT(*)FROM events")==events_before);CHECK(archive.get_json(id,"main",capture.source_ids[0],out,error));CHECK(out.dump()==message.dump());
        sqlite3_close(db.value);db.value=nullptr;
        // Keep the existing1MiB quota contract unchanged; orphan physical bytes
        // count even though they have no SQLite row.
        const auto quota_root=root/"quota";server_memory_archive::archive small_archive(quota_root,1024*1024,0);
        auto qid=id;qid.profile_id="quota-profile";auto first=small_archive.capture_messages(qid,json::array({message}));CHECK(first.error.empty());CHECK(first.source_ids.size()==1);
        const auto qprofile=quota_root/hash_sha256_hex(qid.profile_id.data(),qid.profile_id.size());
        {std::ofstream orphan(qprofile/"owned-orphan.dat",std::ios::binary);std::array<char,64*1024> chunk{};for(int i=0;i<15;++i)orphan.write(chunk.data(),chunk.size());CHECK(bool(orphan));}
        std::string source;error.clear();CHECK(!small_archive.append_event(qid,"main","tool","message","success",json({{"content","Refuse quota expansion"}}),source,error));CHECK(error.find("quota")!=std::string::npos);
        CHECK(small_archive.get_json(qid,"main",first.source_ids[0],out,error));CHECK(out.dump()==message.dump());
        legacy_fixture(root/"legacy");
        CHECK(root.parent_path()==cwd);fs::remove_all(root);owned=false;
        std::printf("archive storage: %u CPU fixture checks passed\n",checks);return 0;
    }catch(const std::exception & e){std::fprintf(stderr,"%s\n",e.what());std::error_code ec;
        if(owned && root.parent_path()==cwd)fs::remove_all(root,ec);return 1;}
#endif
}
