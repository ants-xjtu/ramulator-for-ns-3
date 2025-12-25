#include <vector>

#include "base/base.h"
#include "dram_controller/controller.h"
#include "dram_controller/refresh.h"

namespace Ramulator {

class HBMRefresh : public IRefreshManager, public Implementation {
  RAMULATOR_REGISTER_IMPLEMENTATION(IRefreshManager, HBMRefresh, "HBMRefresh", "All-Bank Refresh scheme for HBM.")
  private:
    Clk_t m_clk = 0;
    IDRAM* m_dram;
    IDRAMController* m_ctrl;

    int m_dram_org_levels = -1;

    int m_nrefi = -1;
    int m_ref_req_id = -1;
    Clk_t m_next_refresh_cycle = -1;

  public:
    void init() override { 
      m_ctrl = cast_parent<IDRAMController>();
    };

    void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
      m_dram = m_ctrl->m_dram;

      m_dram_org_levels = m_dram->m_levels.size();

      m_nrefi = m_dram->m_timing_vals("nREFI");
      m_ref_req_id = m_dram->m_requests("all-bank-refresh");

      m_next_refresh_cycle = m_nrefi;
    };

    void tick() override {
      m_clk++;

      if (m_clk == m_next_refresh_cycle) {
        m_next_refresh_cycle += m_nrefi;
        std::vector<int> addr_vec(m_dram_org_levels, -1);
        addr_vec[0] = m_ctrl->m_channel_id; // channel
        // addr_vec[1] = r;
        Request req(addr_vec, m_ref_req_id);

        bool is_success = m_ctrl->priority_send(req);
        if (!is_success) {
        throw std::runtime_error("Failed to send refresh!");
        }
      }
    };
};

}       // namespace Ramulator
