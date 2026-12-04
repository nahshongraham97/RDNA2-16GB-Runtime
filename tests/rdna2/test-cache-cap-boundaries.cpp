#include "../../tools/server/server-auto-ssd.h"
#include <iostream>
int main() {
 using namespace server_auto_ssd;
 unsigned count=0;
 auto check=[&](bool pass){++count;if(!pass)throw std::runtime_error("cap boundary failure");};
 check(max_file_limit==12000000000ull);
 check(max_file_limit>0xffffffffull);
 check(!admit(0,UINT64_MAX));
 check(admit(max_file_limit,max_file_limit+ram_reserve));
 check(!admit(max_file_limit,max_file_limit+ram_reserve-1));
 check(!admit(max_file_limit+1,UINT64_MAX));
 check(admit(805306368ull,805306368ull+ram_reserve));
 check(admit(5000000000ull,5000000000ull+ram_reserve));
 check(!admit(max_file_limit,6ull*1024*1024*1024));
 check(saved_size_matches(max_file_limit,max_file_limit,max_file_limit));
 check(!saved_size_matches(max_file_limit+1,max_file_limit+1,max_file_limit+1));
 check(!saved_size_matches(max_file_limit,max_file_limit-1,max_file_limit));
 check(!saved_size_matches(max_file_limit,max_file_limit,max_file_limit-1));
 check(post_save_admit(ram_reserve));
 check(!post_save_admit(ram_reserve-1));
 std::cout<<count<<" CPU cap/RAM boundary checks passed\n";
}