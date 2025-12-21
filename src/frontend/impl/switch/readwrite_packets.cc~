#include <iostream>

#include "frontend/frontend.h"

namespace Ramulator {
  class ReadWritePacket : public IFrontEnd, public Implementation {
    RAMULATOR_REGISTER_IMPLEMENTATION(IFrontEnd, ReadWritePacket, "ReadWritePacket", "Read/Write network packets from/to HBM in network switch.");

  private:
    int m_num_expected_insts;
 
  public:
    void init() override {
      m_num_expected_insts = param<int>("num_expected_insts").desc("Number of instruction that the frontend should execute.").required(); 
    }

    void tick() override {
      //do nothing
    }
    
    bool is_finished() override {
      //TODO: FIX THIS
      return false;
    }

    bool receive_external_requests(int req_type_id, Addr_t addr, int source_id, std::function<void(Request&)> callback) override {
      bool is_success = m_memory_system->send({addr, req_type_id, source_id, callback});
      return is_success;
    }

    
  };
  
}
