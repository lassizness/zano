#include "../../../src/common/native_rpc_origin.h"
#include <cassert>
#include <string>
#include <utility>
#include <vector>
int main()
{
  using headers = std::vector<std::pair<std::string,std::string>>;
  using native_rpc::server_to_server_origin;
  assert(server_to_server_origin(headers{}));
  assert(server_to_server_origin(headers{{"Content-Type","application/json"},{"CryptoPlatform-Access-Token","token"}}));
  for (const auto* name : {"Origin","origin","ORIGIN","oRiGiN"})
    for (const auto* value : {"","null","https://example.test","chrome-extension://old"})
      assert(!server_to_server_origin(headers{{"Content-Type","application/json"},{name,value}}));
  assert(server_to_server_origin(headers{{"X-Origin","proxy"}}));
}
