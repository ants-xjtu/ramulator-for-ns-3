#ifndef RAMULATOR_CONTROLLER_CONTROLLER_H
#define RAMULATOR_CONTROLLER_CONTROLLER_H

#include <functional>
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

    std::function<void(int)> m_req_enqueue_callback;
    std::function<void(int)> m_req_dequeue_callback;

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

    virtual void set_req_enqueue_callback(std::function<void(int)> cb) {
      m_req_enqueue_callback = cb;
    }

    virtual void set_req_dequeue_callback(std::function<void(int)> cb) {
      m_req_dequeue_callback = cb;
    }
};

}       // namespace Ramulator

#endif  // RAMULATOR_CONTROLLER_CONTROLLER_H
