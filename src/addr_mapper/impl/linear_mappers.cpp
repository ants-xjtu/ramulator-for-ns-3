#include <ostream>
#include <vector>

#include "base/base.h"
#include "base/utils.h"
#include "dram/dram.h"
#include "addr_mapper/addr_mapper.h"
#include "memory_system/memory_system.h"

namespace Ramulator {

class LinearMapperBase : public IAddrMapper {
  public:
    IDRAM* m_dram = nullptr;

    int m_num_levels = -1;          // How many levels in the hierarchy?
    std::vector<int> m_addr_bits;   // How many address bits for each level in the hierarchy?
    Addr_t m_tx_offset = -1;

    int m_col_bits_idx = -1;
    int m_row_bits_idx = -1;
    int m_bg_bits_idx = -1;

  protected:
    void setup(IFrontEnd* frontend, IMemorySystem* memory_system) {
      m_dram = memory_system->get_ifce<IDRAM>();

      // Populate m_addr_bits vector with the number of address bits for each level in the hierachy
      const auto& count = m_dram->m_organization.count;
      m_num_levels = count.size();
      m_addr_bits.resize(m_num_levels);
      for (size_t level = 0; level < m_addr_bits.size(); level++) {
        m_addr_bits[level] = calc_log2(count[level]);
      }

      // Last (Column) address have the granularity of the prefetch size
      m_addr_bits[m_num_levels - 1] -= calc_log2(m_dram->m_internal_prefetch_size);

      int tx_bytes = m_dram->m_internal_prefetch_size * m_dram->m_channel_width / 8;
      m_tx_offset = calc_log2(tx_bytes);

      // Determine where are the row and col bits for ChRaBaRoCo and RoBaRaCoCh
      try {
        m_row_bits_idx = m_dram->m_levels("row");
        m_bg_bits_idx = m_dram->m_levels("bankgroup");
      } catch (const std::out_of_range& r) {
        throw std::runtime_error(fmt::format("Organization \"row\" not found in the spec, cannot use linear mapping!"));
      }

      // Assume column is always the last level
      m_col_bits_idx = m_num_levels - 1;

      // std::cout << "Channel: " << count[0] << std::endl;
      // std::cout << "Bankgroup: " << count[1] << std::endl;
      // std::cout << "Bank: " << count[2] << std::endl;
      // std::cout << "Row: " << count[3] << std::endl;
      // std::cout << "Column: " << count[4] << std::endl;
      // std::cout << "tx offset: " << m_tx_offset << std::endl;
      // std::cout << std::endl;
    }
};


class ChRaBaRoCo final : public LinearMapperBase, public Implementation {
  RAMULATOR_REGISTER_IMPLEMENTATION(IAddrMapper, ChRaBaRoCo, "ChRaBaRoCo", "Applies a trival mapping to the address.");

  public:
    void init() override { };

    void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
      LinearMapperBase::setup(frontend, memory_system);
    }

    void apply(Request& req) override {
      req.addr_vec.resize(m_num_levels, -1);
      Addr_t addr = req.addr >> m_tx_offset;
      for (int i = m_addr_bits.size() - 1; i >= 0; i--) {
        req.addr_vec[i] = slice_lower_bits(addr, m_addr_bits[i]);
      }
    }
};


class RoBaRaCoCh final : public LinearMapperBase, public Implementation {
  RAMULATOR_REGISTER_IMPLEMENTATION(IAddrMapper, RoBaRaCoCh, "RoBaRaCoCh", "Applies a RoBaRaCoCh mapping to the address.");

  public:
    void init() override { };

    void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
      LinearMapperBase::setup(frontend, memory_system);
    }

    void apply(Request& req) override {
      req.addr_vec.resize(m_num_levels, -1);
      Addr_t addr = req.addr >> m_tx_offset;
      req.addr_vec[0] = slice_lower_bits(addr, m_addr_bits[0]);
      req.addr_vec[m_addr_bits.size() - 1] = slice_lower_bits(addr, m_addr_bits[m_addr_bits.size() - 1]);
      for (int i = 1; i <= m_row_bits_idx; i++) {
        req.addr_vec[i] = slice_lower_bits(addr, m_addr_bits[i]);
      }
    }
};


class MOP4CLXOR final : public LinearMapperBase, public Implementation {
  RAMULATOR_REGISTER_IMPLEMENTATION(IAddrMapper, MOP4CLXOR, "MOP4CLXOR", "Applies a MOP4CLXOR mapping to the address.");

  public:
    void init() override { };

    void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
      LinearMapperBase::setup(frontend, memory_system);
    }

    void apply(Request& req) override {
      req.addr_vec.resize(m_num_levels, -1);
      Addr_t addr = req.addr >> m_tx_offset;
      req.addr_vec[m_col_bits_idx] = slice_lower_bits(addr, 2);
      for (int lvl = 0 ; lvl < m_row_bits_idx ; lvl++)
          req.addr_vec[lvl] = slice_lower_bits(addr, m_addr_bits[lvl]);
      req.addr_vec[m_col_bits_idx] += slice_lower_bits(addr, m_addr_bits[m_col_bits_idx]-2) << 2;
      req.addr_vec[m_row_bits_idx] = (int) addr;

      int row_xor_index = 0; 
      for (int lvl = 0 ; lvl < m_col_bits_idx ; lvl++){
        if (m_addr_bits[lvl] > 0){
          int mask = (req.addr_vec[m_col_bits_idx] >> row_xor_index) & ((1<<m_addr_bits[lvl])-1);
          req.addr_vec[lvl] = req.addr_vec[lvl] xor mask;
          row_xor_index += m_addr_bits[lvl];
        }
      }
    }
};

  /** RoBaBgCoCh address mapper, used in HBM with legacy mode
   * ----------------------------------------------------------------
   * |         Row        | Bank | Bank Group | Column |   Channel  |
   * ----------------------------------------------------------------
   */
  class RoBaBgCoCh final : public LinearMapperBase, public Implementation {
    RAMULATOR_REGISTER_IMPLEMENTATION(IAddrMapper, RoBaBgCoCh, "RoBaBgCoCh", "Applies a RoBaBgCoCh mapping to the address");

  public:
    void init() override { 
    };

    void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
      LinearMapperBase::setup(frontend, memory_system);
    }

    void apply(Request& req) override {
      req.addr_vec.resize(m_num_levels, -1);
      Addr_t addr = req.addr >> m_tx_offset;
      //set channel
      req.addr_vec[0] = slice_lower_bits(addr, m_addr_bits[0]);
      //set column
      req.addr_vec[m_col_bits_idx] = slice_lower_bits(addr, m_addr_bits[m_col_bits_idx]); 
      //set bg, ba and ro
      for (int lvl = 1; lvl < m_col_bits_idx; lvl++) {
        //this check may be reduntant
        if (m_addr_bits[lvl] > 0) {
          req.addr_vec[lvl] = slice_lower_bits(addr, m_addr_bits[lvl]);
        }
      }
      // std::cout << "Channel: " << req.addr_vec[0] << std::endl;
      // std::cout << "Bankgroup: " << req.addr_vec[1] << std::endl;
      // std::cout << "Bank: " << req.addr_vec[2] << std::endl;
      // std::cout << "Row: " << req.addr_vec[3] << std::endl;
      // std::cout << "Column: " << req.addr_vec[4] << std::endl;
      // std::cout << std::endl;
    }
  };

class RoBaBgChCo final: public LinearMapperBase, public Implementation {
   RAMULATOR_REGISTER_IMPLEMENTATION(IAddrMapper, RoBaBgChCo, "RoBaBgChCo", "Applies a RoBaBgCoCh mapping to the address");
public:
  void init() override { };

  void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
    LinearMapperBase::setup(frontend, memory_system);
  }
 
  void apply(Request& req) override {
    req.addr_vec.resize(m_num_levels, -1);
    Addr_t addr = req.addr >> m_tx_offset;
    req.addr_vec[m_col_bits_idx] = slice_lower_bits(addr, m_addr_bits[m_col_bits_idx]);
    req.addr_vec[0] = slice_lower_bits(addr, m_addr_bits[0]);
    for (int lvl = 1; lvl < m_col_bits_idx; lvl++) {
      if (m_addr_bits[lvl] > 0) {
        req.addr_vec[lvl] = slice_lower_bits(addr, m_addr_bits[lvl]);
      }
    }
  }
}; 


class RoCoBaBgCh final: public LinearMapperBase, public Implementation {
   RAMULATOR_REGISTER_IMPLEMENTATION(IAddrMapper, RoCoBaBgCh, "RoCoBaBgCh", "Applies a RoCoBgCh mapping to the address");
public:
  void init() override { };

  void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
    LinearMapperBase::setup(frontend, memory_system);
  }
 
  void apply(Request& req) override {
    req.addr_vec.resize(m_num_levels, -1);
    Addr_t addr = req.addr >> m_tx_offset;
    req.addr_vec[0] = slice_lower_bits(addr, m_addr_bits[0]);
    for (int lvl = 1; lvl < m_row_bits_idx; lvl++) {
      if (m_addr_bits[lvl] > 0) {
        req.addr_vec[lvl] = slice_lower_bits(addr, m_addr_bits[lvl]);
      }
    }
    req.addr_vec[m_col_bits_idx] = slice_lower_bits(addr, m_addr_bits[m_col_bits_idx]);
    req.addr_vec[m_row_bits_idx] = slice_lower_bits(addr, m_addr_bits[m_row_bits_idx]);
    // std::cout << "Channel: " << req.addr_vec[0] << std::endl;
    // std::cout << "Bankgroup: " << req.addr_vec[1] << std::endl;
    // std::cout << "Bank: " << req.addr_vec[2] << std::endl;
    // std::cout << "Row: " << req.addr_vec[3] << std::endl;
    // std::cout << "Column: " << req.addr_vec[4] << std::endl;
    // std::cout << std::endl;
  }
}; 

class RoBaChCoBg final: public LinearMapperBase, public Implementation {
   RAMULATOR_REGISTER_IMPLEMENTATION(IAddrMapper, RoBaChCoBg, "RoBaChCoBg", "Applies a RoBaBgCoCh mapping to the address");
public:
  void init() override { };

  void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
    LinearMapperBase::setup(frontend, memory_system);
  }
 
  void apply(Request& req) override {
    req.addr_vec.resize(m_num_levels, -1);
    Addr_t addr = req.addr >> m_tx_offset;
    req.addr_vec[m_bg_bits_idx] = slice_lower_bits(addr, m_addr_bits[m_bg_bits_idx]);
    req.addr_vec[m_col_bits_idx] = slice_lower_bits(addr, m_addr_bits[m_col_bits_idx]); 
    req.addr_vec[0] = slice_lower_bits(addr, m_addr_bits[0]);
    for (int lvl = 2; lvl < m_col_bits_idx; lvl++) {
      if (m_addr_bits[lvl] > 0) {
        req.addr_vec[lvl] = slice_lower_bits(addr, m_addr_bits[lvl]);
      }
    }
    // std::cout << "Channel: " << req.addr_vec[0] << std::endl;
    // std::cout << "Bankgroup: " << req.addr_vec[1] << std::endl;
    // std::cout << "Bank: " << req.addr_vec[2] << std::endl;
    // std::cout << "Row: " << req.addr_vec[3] << std::endl;
    // std::cout << "Column: " << req.addr_vec[4] << std::endl;
    // std::cout << std::endl;
  }
}; 

class RoCo3BaCo2Bg final: public LinearMapperBase, public Implementation {
  RAMULATOR_REGISTER_IMPLEMENTATION(IAddrMapper, RoCo3BaCo2Bg, "RoCo3BaCo2Bg", "Applies a RoCo3BaCo2Bg mapping to the address");
public:
 void init() override { };

 void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
   LinearMapperBase::setup(frontend, memory_system);
 }

 void apply(Request& req) override {
   req.addr_vec.resize(m_num_levels, -1);
   Addr_t addr = req.addr >> m_tx_offset;
   req.addr_vec[0] = slice_lower_bits(addr, m_addr_bits[0]); // channel
   req.addr_vec[1] = slice_lower_bits(addr, m_addr_bits[1]); // bankgroup
   auto col_low = slice_lower_bits(addr, 2); 
   req.addr_vec[2] = slice_lower_bits(addr, m_addr_bits[2]); // bank
   auto col_high = slice_lower_bits(addr, 3);
   req.addr_vec[3] = slice_lower_bits(addr, m_addr_bits[3]); // row
   req.addr_vec[4] = (col_high << 2) + col_low; // column
 }
};

class RoCo4Bg1BaCo1Bg1 final: public LinearMapperBase, public Implementation {
  RAMULATOR_REGISTER_IMPLEMENTATION(IAddrMapper, RoCo4Bg1BaCo1Bg1, "RoCo4Bg1BaCo1Bg1", "Applies a RoCo4Bg1BaCo1Bg1 mapping to the address");
public:
 void init() override { };

 void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
   LinearMapperBase::setup(frontend, memory_system);
 }

 void apply(Request& req) override {
   req.addr_vec.resize(m_num_levels, -1);
   Addr_t addr = req.addr >> m_tx_offset;
   req.addr_vec[0] = slice_lower_bits(addr, m_addr_bits[0]); // channel
   auto bg_low = slice_lower_bits(addr, 1);
   auto col_low = slice_lower_bits(addr, 1);
   req.addr_vec[2] = slice_lower_bits(addr, m_addr_bits[2]); // bank;
   auto bg_high = slice_lower_bits(addr, 1);
   req.addr_vec[1] = (bg_high << 1) + bg_low; // bankgroup
   auto col_high = slice_lower_bits(addr, 4);
   req.addr_vec[3] = slice_lower_bits(addr, m_addr_bits[3]); // row
   req.addr_vec[4] = (col_high << 2) + col_low; // column
 }
};

class RoBg1BaCoBg1 final: public LinearMapperBase, public Implementation {
  RAMULATOR_REGISTER_IMPLEMENTATION(IAddrMapper, RoBg1BaCoBg1, "RoBg1BaCoBg1", "Applies a RoBg1BaCoBg1 mapping to the address");
public:
 void init() override { };

 void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
   LinearMapperBase::setup(frontend, memory_system);
 }

 void apply(Request& req) override {
   req.addr_vec.resize(m_num_levels, -1);
   Addr_t addr = req.addr >> m_tx_offset;
   req.addr_vec[0] = slice_lower_bits(addr, m_addr_bits[0]); // channel
   auto bg_low = slice_lower_bits(addr, 1);
   req.addr_vec[4] = slice_lower_bits(addr, m_addr_bits[4]); // column
   req.addr_vec[2] = slice_lower_bits(addr, m_addr_bits[2]); // bank;
   auto bg_high = slice_lower_bits(addr, 1);
   req.addr_vec[1] = (bg_high << 1) + bg_low; // bankgroup
   req.addr_vec[3] = slice_lower_bits(addr, m_addr_bits[3]); // row
 }
};

class RoCo3Bg1BaCo2Bg1 final: public LinearMapperBase, public Implementation {
  RAMULATOR_REGISTER_IMPLEMENTATION(IAddrMapper, RoCo3Bg1BaCo2Bg1, "RoCo3Bg1BaCo2Bg1", "Applies a RoCo3Bg1BaCo2Bg1 mapping to the address");
public:
 void init() override { };

 void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
   LinearMapperBase::setup(frontend, memory_system);
 }

 void apply(Request& req) override {
   req.addr_vec.resize(m_num_levels, -1);
   Addr_t addr = req.addr >> m_tx_offset;
   req.addr_vec[0] = slice_lower_bits(addr, m_addr_bits[0]); // channel
   auto bg_low = slice_lower_bits(addr, 1);
   auto col_low = slice_lower_bits(addr, 2);
   req.addr_vec[2] = slice_lower_bits(addr, m_addr_bits[2]); // bank;
   auto bg_high = slice_lower_bits(addr, 1);
   req.addr_vec[1] = (bg_high << 1) + bg_low;                            // bankgroup
   auto col_high = slice_lower_bits(addr, 3);
   req.addr_vec[3] = slice_lower_bits(addr, m_addr_bits[3]); // row
   req.addr_vec[4] = (col_high << 2) + col_low;                          // column

  //  std::cout << "Channel: " << req.addr_vec[0] << std::endl;
  //  std::cout << "Bankgroup: " << req.addr_vec[1] << std::endl;
  //  std::cout << "Bank: " << req.addr_vec[2] << std::endl;
  //  std::cout << "Row: " << req.addr_vec[3] << std::endl;
  //  std::cout << "Column: " << req.addr_vec[4] << std::endl;
  //  std::cout << std::endl;

 }
};

  /* Address mapper for HBM2 with pesudo channel enabled
   * TODO: determine address mapping mechanism
   * -------------------------------------------------------------------------
   * |      Row      | Bank | Bank Group | Column | Pesudo Channel | Channel |
   * -------------------------------------------------------------------------
   */
  class HBM2AddrMapper final : public LinearMapperBase, public Implementation {
    RAMULATOR_REGISTER_IMPLEMENTATION(IAddrMapper, HBM2AddrMapper, "HBM2AdderMapper", "Applies a HBM2AdderMapper mapping to the address");
   
  public:
    void init() override { };

    void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
      LinearMapperBase::setup(frontend, memory_system);
    }

    void apply(Request& req) override {
      //TODO: Implement mapping mechanism for HBM2(pesudo channel mode)
      req.addr_vec.resize(m_num_levels, -1);
      Addr_t addr = req.addr >> m_tx_offset;
      //set channel
      req.addr_vec[0] = slice_lower_bits(addr, m_addr_bits[0]);
      //set pesudo channel
      req.addr_vec[1] = slice_lower_bits(addr, m_addr_bits[1]);
      //set column
      req.addr_vec[m_col_bits_idx] = slice_lower_bits(addr, m_addr_bits[m_col_bits_idx]);
      //set bg, ba and ro
      for (int lvl = 1; lvl < m_col_bits_idx; lvl++) {
        //this check may be reduntant
        if (m_addr_bits[lvl] > 0) {
          req.addr_vec[lvl] = slice_lower_bits(addr, m_addr_bits[lvl]);
        }
      } 
    }
  };

  
}   // namespace Ramulator
