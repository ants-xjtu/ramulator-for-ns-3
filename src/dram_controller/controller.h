#ifndef RAMULATOR_CONTROLLER_CONTROLLER_H
#define RAMULATOR_CONTROLLER_CONTROLLER_H

#include <spdlog/spdlog.h>
#include <vector>
#include <yaml-cpp/yaml.h>

#include "base/base.h"
#include "base/request.h"
#include "dram/dram.h"
#include "scheduler.h"
#include "plugin.h"
#include "refresh.h"


namespace Ramulator {

class IDRAMController : public Clocked<IDRAMController> {
  RAMULATOR_REGISTER_INTERFACE(IDRAMController, "Controller", "Memory Controller Interface");

  public:
    IDRAM*  m_dram = nullptr;          
    IScheduler*   m_scheduler = nullptr;
    IRefreshManager*   m_refresh = nullptr;
    std::function<void(int)> wakeup_callback; // wake up upper level to send request

    int m_channel_id = -1; 
  public:
    /**
     * @brief       Send a request to the memory controller.
     * 
     * @param    req        The request to be enqueued.
     * @return   true       Successful.
     * @return   false      Failed (e.g., buffer full).
     */
    virtual bool send(Request& req) = 0;

    virtual bool send_batch(std::vector<Request>& batch) = 0;

    /**
     * @brief       Send a high-priority request to the memory controller.
     * 
     */
    virtual bool priority_send(Request& req) = 0;

    /**
     * @brief       Ticks the memory controller.
     * 
     */
    virtual void tick() = 0;

    virtual size_t get_row_read_miss_times() const = 0;
    virtual size_t get_row_read_access_times() const = 0;
    virtual size_t get_row_write_miss_times() const = 0;
    virtual size_t get_row_write_access_times() const = 0;

    virtual void set_wakeup_callback(std::function<void(int)> cb) {
      wakeup_callback = cb;
    }
};

}       // namespace Ramulator

#endif  // RAMULATOR_CONTROLLER_CONTROLLER_H
