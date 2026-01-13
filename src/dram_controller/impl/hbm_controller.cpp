#include "base/request.h"
#include "dram_controller/controller.h"
#include "memory_system/memory_system.h"
#include <vector>

namespace Ramulator {

class HBMController final : public IDRAMController, public Implementation {
  RAMULATOR_REGISTER_IMPLEMENTATION(IDRAMController, HBMController, "HBMController", "A HBM controller.");
  private:
    std::vector<Request> pending;          // A queue for read requests that are about to finish (callback after RL)

    ReqBuffer m_active_buffer;            // Buffer for requests being served. This has the highest priority 
    ReqBuffer m_priority_buffer;          // Buffer for high-priority requests (e.g., maintenance like refresh).
    ReqBuffer m_txn_queue;                // Buffer for transactions

    int m_row_addr_idx = -1;

    bool  m_is_write_mode = true;

    size_t m_read_cnts = 0;
    size_t m_write_cnts = 0;

    std::vector<IControllerPlugin*> m_plugins;

    size_t s_num_row_read_access = 0;    
    size_t s_num_row_read_misses = 0;
    size_t s_num_row_write_access = 0;
    size_t s_num_row_write_misses = 0;

    size_t m_atomic_opsize = 0;

    //TODO: additive statistics
    size_t s_num_total_send = 0;
    size_t s_num_read_send = 0;
    size_t s_num_write_send = 0;
    size_t s_num_others_send = 0;
  
    size_t s_num_read_access = 0;
    size_t s_num_write_access = 0;

    size_t m_batch_size = 32;

    bool need_wake = false;
  public:
    void init() override {
      m_scheduler = create_child_ifce<IScheduler>();
      m_refresh = create_child_ifce<IRefreshManager>();    

      if (m_config["plugins"]) {
        YAML::Node plugin_configs = m_config["plugins"];
        for (YAML::iterator it = plugin_configs.begin(); it != plugin_configs.end(); ++it) {
          m_plugins.push_back(create_child_ifce<IControllerPlugin>(*it));
        }
      }
      
      //TODO: register stats
      register_stat(s_num_total_send).name("total received requests");
      register_stat(s_num_read_send).name("total read requests");
      register_stat(s_num_write_send).name("total write requests");
      register_stat(s_num_others_send).name("total other requests");

      register_stat(s_num_read_access).name("total read requests accessing dram");
      register_stat(s_num_write_access).name("total write requests accessing dram");

      register_stat(s_num_row_read_misses).name("total row buffer read miss times");
      register_stat(s_num_row_write_misses).name("total row buffer write miss times");
      register_stat(s_num_row_read_access).name("total row buffer read access times");
      register_stat(s_num_row_write_access).name("total row buffer write access times");
    };

    void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
      m_dram = memory_system->get_ifce<IDRAM>();
      m_row_addr_idx = m_dram->m_levels("row");
      m_priority_buffer.max_size = 64;
      m_txn_queue.max_size = 64;
      m_batch_size = 32;
    //   m_write_buffer.max_size = 2000;
      //TODO: set one atomic operation size
      m_atomic_opsize = m_dram->m_internal_prefetch_size * m_dram->m_channel_width / 8;
      //TODO: set write buffer size, according to write request queue size
    //   m_buffer_size = m_write_buffer.max_size * m_atomic_opsize;
    };

    bool send(Request& req) override {
      req.final_command = m_dram->m_request_translations(req.type_id);

      // Forward existing write requests to incoming read requests
      // TODO: If incoming read request hit one existing write request, then retrieve data directly
      // from write buffer and cancel this write request.
      // if (req.type_id == Request::Type::Read) {
      //   auto compare_addr = [req](const Request& wreq) {
      //     return wreq.addr == req.addr;
      //   };
      //   auto it = std::find_if(m_txn_queue.begin(), m_txn_queue.end(), compare_addr);
      //   if (it != m_txn_queue.end()) {
      //     // The request will depart at the next cycle
      //     req.arrive = m_clk;
      //     req.depart = m_clk + 1;
      //     pending.emplace_back(req);
      //     // TODO: update some statics
      //   //   s_num_write_cancel++;
      //     s_num_read_send++;
      //     s_num_total_send++;
      //     // s_num_read_forward++;
      //   //   if (req.callback)
      //   //     req.callback(req);
      //     return true;
      //   }
      // }

      // Else, enqueue them to corresponding buffer based on request type id
      bool is_success = false;
      req.arrive = m_clk;
      if        (req.type_id == Request::Type::Read) {
        is_success = m_txn_queue.enqueue(req);
      } else if (req.type_id == Request::Type::Write) {
        is_success = m_txn_queue.enqueue(req);
      } else {
        throw std::runtime_error("Invalid request type!");
      }
      if (!is_success) {
        // We could not enqueue the request
        req.arrive = -1;
        return false;
      } else {
        // Request sent successfully
        // TODO: update some statistics
        s_num_total_send++;
        if (req.type_id == Request::Type::Read) {
          s_num_read_send++;
        } else if (req.type_id == Request::Type::Write) {
          s_num_write_send++;
          //m_buffer_used += m_atomic_opsize;
        }
      }

      return true;
    };

    bool send_batch(std::vector<Request>& batch) override {
      // std::cout << "hbm controller: send batch, size: " << batch.size() << std::endl;
      if (m_txn_queue.size() + batch.size() > m_txn_queue.max_size) {
        return false;
      }

      for (auto &req : batch) {
        // std::cout << "hbm controller: send req type: " << req.type_id << std::endl;
        send(req);
      }

      // std::cout << "hbm controller: send batch done" << std::endl;

      if (m_txn_queue.size() + m_batch_size > m_txn_queue.max_size) {
        // txn queue is full, need wakeup
        need_wake = true;
      }

      return true;
    }

    bool priority_send(Request& req) override {
      req.final_command = m_dram->m_request_translations(req.type_id);

      bool is_success = false;
      is_success = m_priority_buffer.enqueue(req);
      if (is_success) {
        // Request sent successfully
        // TODO: update some statistics
        s_num_total_send++;
        if (req.type_id == Request::Type::Read) {
          s_num_read_send++;
        } else if (req.type_id == Request::Type::Write) {
          s_num_write_send++;
        //   m_buffer_used += m_atomic_opsize;
        } else {
          //TODO: check request type must be refersh
          s_num_others_send++;
        }
      }
      return is_success;
    }

    void tick() override {
      m_clk++;
        
      /*       
      std::cout << "tick: " << m_clk << std::endl;
      std::cout << "controller: " << m_channel_id << std::endl;
      std::cout << "write queue size: " << m_write_buffer.size() << std::endl;
	  std::cout << "read queue size: " << m_read_buffer.size() << std::endl;
      std::cout << "pending queue size: " << pending.size() << std::endl;   
      */
      // 1. Serve completed reads
      //serve_completed_reads_hit();
      serve_completed_reads();
      m_refresh->tick();

      // 2. Try to find a request to serve.
      ReqBuffer::iterator req_it;
      ReqBuffer* buffer = nullptr;
      bool request_found = schedule_request(req_it, buffer);

      // 3. Update all plugins
      for (auto plugin : m_plugins) {
        plugin->update(request_found, req_it);
      }

      // 4. Finally, issue the commands to serve the request
      if (request_found) {
        // If we find a real request to serve
        m_dram->issue_command(req_it->command, req_it->addr_vec);
        // std::cout << "issue cmd: " << req_it->command << " at tick " << m_clk << std::endl;
        // std::cout << "issue cmd to " << req_it->addr_vec[0] << " " << req_it->addr_vec[1] << " " << req_it->addr_vec[2] << std::endl;
        // std::cout << std::endl;
        // If we are issuing the last command, set depart clock cycle and move the request to the pending queue
        if (req_it->command == req_it->final_command) {
          if (req_it->type_id == Request::Type::Read) {
            req_it->depart = m_clk + m_dram->m_read_latency;
            pending.push_back(*req_it);
            s_num_row_read_access++;
            m_read_cnts++;
          } else if (req_it->type_id == Request::Type::Write) {
            // TODO: Add code to update statistics
            req_it->depart = m_clk + m_dram->m_write_latency;
            pending.push_back(*req_it);
            s_num_row_write_access++;
            m_write_cnts++;
          }
          buffer->remove(req_it);
        } else {
          if (m_dram->m_command_meta(req_it->command).is_opening) {
            m_active_buffer.enqueue(*req_it);
            buffer->remove(req_it);
            int read_cmd = m_dram->m_request_translations(Request::Type::Read);
            int write_cmd = m_dram->m_request_translations(Request::Type::Write);
            if (req_it->final_command == read_cmd) {
              s_num_row_read_misses++;
            } else if (req_it->final_command == write_cmd) {
              s_num_row_write_misses++;
            }
          }
        }
      }

      if (m_txn_queue.size() + m_batch_size <= m_txn_queue.max_size) {
        // if there is enough room, wake the upper level to send next batch
        if (need_wake && wakeup_callback) {
          need_wake = false;
          wakeup_callback(m_channel_id);
        }
      }
    };

    size_t get_row_read_miss_times() const override {
      return s_num_row_read_misses;
    }

    size_t get_row_read_access_times() const override {
      return s_num_row_write_access;
    }

    size_t get_row_write_miss_times() const override {
      return s_num_row_write_misses;
    }

    size_t get_row_write_access_times() const override {
      return s_num_row_write_access;
    }
  /*
    void finalize() {
      YAML::Emitter emitter;
      emitter << YAML::BeginMap;
      print_stats(emitter);
      emitter << YAML::EndMap;
      std::cout << emitter.c_str() << std::endl;
    }
  */
  private:
    /**
     * @brief    Helper function to serve the completed read requests
     * @details
     * This function is called at the beginning of the tick() function.
     * It checks the pending queue to see if the top request has received data from DRAM.
     * If so, it finishes this request by calling its callback and poping it from the pending queue.
     */
    void serve_completed_reads() {
      if (pending.size()) {
        // Check the first pending request
        for (auto it = pending.begin(); it != pending.end(); ++it) {
          auto req = *it;
          if (req.depart <= m_clk) {
            // Request received data from dram
            if (req.depart - req.arrive > 1) {
              // Check if this requests accesses the DRAM or is being forwarded.
              // TODO add the stats back
              if (req.type_id == Request::Type::Read) {
                s_num_read_access++;
              } else if (req.type_id == Request::Type::Write) {
                s_num_write_access++;
              }
            } else {
              // TODO: add the stats back
                // s_num_read_forward++;
            }
            
            if (req.callback) {
              // If the request comes from outside (e.g., processor), call its callback
              req.callback(req);
            }

            // Finally, remove this request from the pending queue
            pending.erase(it);

            // stop scan
            return;
          }
        }
      };
    };

    bool schedule_request(ReqBuffer::iterator& req_it, ReqBuffer*& req_buffer) {
      bool request_found = false;
      // Step 1, schedule activate command
      if (req_it = m_scheduler->get_best_request(m_active_buffer); req_it != m_active_buffer.end()) {
        if (m_dram->check_ready(req_it->command, req_it->addr_vec)) {
          request_found = true;
          req_buffer = &m_active_buffer;
        }
      }

      // Step 2, schedule refresh command
      if (!request_found) {
        if (m_priority_buffer.size() != 0) {
          req_buffer = &m_priority_buffer;
          req_it = m_priority_buffer.begin();
          req_it->command = m_dram->get_preq_command(req_it->final_command, req_it->addr_vec);
        
          request_found = m_dram->check_ready(req_it->command, req_it->addr_vec);
          if (!request_found & (m_priority_buffer.size() != 0)) {
            return false;
          }
        }

        // Step 3, schedule read/write command 
        if (!request_found) {
          auto& buffer = m_txn_queue;
          if (req_it = m_scheduler->get_best_request(buffer); req_it != buffer.end()) {
            request_found = m_dram->check_ready(req_it->command, req_it->addr_vec);
            req_buffer = &buffer;
          }
        }
      }

      return request_found;
    }
};

}   // namespace Ramulator
