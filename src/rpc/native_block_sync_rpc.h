#pragma once
#include <cstdint>

namespace currency
{
  // Metadata is part of every block-sync response, including error statuses.
  template<class Response>
  void initialize_block_sync_response(Response& response, uint64_t chain_height, uint64_t protocol_version)
  {
    response.blocks.clear();
    response.start_height = 0;
    response.current_height = chain_height;
    response.protocol_version = protocol_version;
    response.status.clear();
  }

  // The HTTP proxy must forward metadata even when there are no blocks.
  template<class Source, class Destination>
  void copy_block_sync_response_header(const Source& source, Destination& destination)
  {
    destination.blocks.clear();
    destination.start_height = source.start_height;
    destination.current_height = source.current_height;
    destination.protocol_version = source.protocol_version;
    destination.status = source.status;
  }
}
