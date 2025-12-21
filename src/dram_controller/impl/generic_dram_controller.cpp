#include "base/request.h"
#include "dram_controller/controller.h"
#include "memory_system/memory_system.h"
#include <iostream>
#include <iterator>

namespace Ramulator {

class GenericDRAMController final : public IDRAMController, public Implementation {
  RAMULATOR_REGISTER_IMPLEMENTATION(IDRAMController, GenericDRAMController, "Generic", "A generic DRAM controller.");
  private:
    std::deque<Request> pending;          // A queue for read requests that are about to finish (callback after RL)

    std::deque<Request> pending_hit;

    ReqBuffer m_active_buffer;            // Buffer for requests being served. This has the highest priority 
    ReqBuffer m_priority_buffer;          // Buffer for high-priority requests (e.g., maintenance like refresh).
    ReqBuffer m_read_buffer;              // Read request buffer
    ReqBuffer m_write_buffer;             // Write request buffer

    int m_row_addr_idx = -1;

    float m_wr_low_watermark;
    float m_wr_high_watermark;
    bool  m_is_write_mode = true;

    size_t m_read_cnts = 0;
    size_t m_write_cnts = 0;
    size_t m_switch_th = 1024;

    std::vector<IControllerPlugin*> m_plugins;

    //size_t s_num_row_hits = 0;
    size_t s_num_row_read_access = 0;    
    size_t s_num_row_read_misses = 0;
    size_t s_num_row_write_access = 0;
    size_t s_num_row_write_misses = 0;
    //size_t s_num_row_conflicts = 0;

    size_t m_atomic_opsize = 0;
  
    //TODO: add write buffer counters
    size_t m_buffer_size = 0;
    size_t m_buffer_used = 0;

    //TODO: additive statistics
    size_t s_num_total_send = 0;
    size_t s_num_read_send = 0;
    size_t s_num_write_send = 0;
    size_t s_num_others_send = 0;
  
    size_t s_num_read_forward = 0;
    size_t s_num_read_access = 0;
    size_t s_num_write_cancel = 0;
    size_t s_num_write_access = 0;
  
    size_t s_num_read_to_write = 0;
    size_t s_num_write_to_read = 0;
  public:
    void init() override {
      m_wr_low_watermark =  param<float>("wr_low_watermark").desc("Threshold for switching back to read mode.").default_val(0.3f);
      m_wr_high_watermark = param<float>("wr_high_watermark").desc("Threshold for switching to write mode.").default_val(0.8f);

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
      register_stat(s_num_read_forward).name("total read requests hitting in write buffer");
      register_stat(s_num_read_access).name("total read requests accessing dram");
      register_stat(s_num_write_access).name("total write requests accessing dram");
      register_stat(s_num_write_cancel).name("total write requests canceled");
      register_stat(s_num_read_to_write).name("total switch times from read to write");
      register_stat(s_num_write_to_read).name("total switch times fromm write to read");
      register_stat(s_num_row_read_misses).name("total row buffer read miss times");
      register_stat(s_num_row_write_misses).name("total row buffer write miss times");
      register_stat(s_num_row_read_access).name("total row buffer read access times");
      register_stat(s_num_row_write_access).name("total row buffer write access times");
    };

    void setup(IFrontEnd* frontend, IMemorySystem* memory_system) override {
      m_dram = memory_system->get_ifce<IDRAM>();
      m_row_addr_idx = m_dram->m_levels("row");
      m_priority_buffer.max_size = 512*3 + 32;
      m_write_buffer.max_size = 2000;
      //TODO: set one atomic operation size
      m_atomic_opsize = m_dram->m_internal_prefetch_size * m_dram->m_channel_width / 8;
      //TODO: set write buffer size, according to write request queue size
      m_buffer_size = m_write_buffer.max_size * m_atomic_opsize;
    };

    bool send(Request& req) override {
      req.final_command = m_dram->m_request_translations(req.type_id);

      // Forward existing write requests to incoming read requests
      // TODO: If incoming read request hit one existing write request, then retrieve data directly
      // from write buffer and cancel this write request.
      if (req.type_id == Request::Type::Read) {
        auto compare_addr = [req](const Request& wreq) {
          return wreq.addr == req.addr;
        };
        auto it = std::find_if(m_write_buffer.begin(), m_write_buffer.end(), compare_addr);
        if (it != m_write_buffer.end()) {
          // The request will depart at the next cycle
          req.arrive = m_clk;
          //req.depart = m_clk + 1;
          req.depart = m_clk;
          //pending_hit.push_back(req);
          // TODO: remove related write requests and make a callback
          m_write_buffer.remove(it);
          // TODO: update some statics
          s_num_write_cancel++;
          s_num_read_send++;
          s_num_total_send++;
          s_num_read_forward++;
          if (req.callback)
            req.callback(req);
          return true;
        }
	    it = std::find_if(m_active_buffer.begin(), m_active_buffer.end(), compare_addr);
	    if (it != m_active_buffer.end()) {
           // The request will depart at the next cycle
          req.arrive = m_clk;
          req.depart = m_clk;
          //pending_hit.push_back(req);
          // TODO: remove related write requests and make a callback
          m_active_buffer.remove(it);
          // TODO: update some statics
          s_num_write_cancel++;
          s_num_read_send++;
          s_num_total_send++;
          s_num_read_forward++;
          if (req.callback)
            req.callback(req);
          return true;
	    }
      }

      // Else, enqueue them to corresponding buffer based on request type id
      bool is_success = false;
      req.arrive = m_clk;
      if        (req.type_id == Request::Type::Read) {
        is_success = m_read_buffer.enqueue(req);
      } else if (req.type_id == Request::Type::Write) {
        is_success = m_write_buffer.enqueue(req);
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
          m_buffer_used += m_atomic_opsize;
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
        std::cout << "issue cmd: " << req_it->command << " at tick " << m_clk << std::endl;
        std::cout << "issue cmd to " << req_it->addr_vec[0] << " " << req_it->addr_vec[1] << " " << req_it->addr_vec[2] << std::endl;
        std::cout << std::endl;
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
        auto& req = pending[0];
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
              s_num_read_forward++;
          }
          
          if (req.callback) {
            // If the request comes from outside (e.g., processor), call its callback
            req.callback(req);
          }
          // Finally, remove this request from the pending queue
          pending.pop_front();
        }
      };
    };


    void serve_completed_reads_hit() {
      while (pending_hit.size()) {
        // Check the first pending request
        auto& req = pending[0];
        if (req.depart <= m_clk) {
          s_num_read_forward++;
          
          if (req.callback) {
            // If the request comes from outside (e.g., processor), call its callback
            req.callback(req);
          }
          // Finally, remove this request from the pending queue
          pending_hit.pop_front();
        } else {
            break;
        }
      }
    };

    /**
     * @brief    Checks if we need to switch to write mode
     * 
     */
    void set_write_mode() {
    //   if (!m_is_write_mode) {
    //     if ( (m_read_buffer.size() < 10 
    //         && (m_write_buffer.size() > m_wr_high_watermark * m_write_buffer.max_size) )
    //         || (m_read_buffer.size() == 0) ) {
    //       m_is_write_mode = true;
    //     //std::cout << "switch to write, read queue length: " << m_read_buffer.size() << std::endl;
	  // s_num_read_to_write++;
    //     }
    //   } else {
    //     if ( (m_read_buffer.size() > 400) || ((m_write_buffer.size() < m_wr_low_watermark * m_write_buffer.max_size) && (m_read_buffer.size() != 0))) {
    //       m_is_write_mode = false;
    //     //std::cout << "switch to read, write queue length: " << m_write_buffer.size() << std::endl;
	  // s_num_write_to_read++;
    //     }
    //   }
      if (!m_is_write_mode) {
        // read
        if (((m_read_cnts == m_switch_th) || (m_read_buffer.size() == 0)) && (m_write_buffer.size() > 0)) {
          m_read_cnts = 0;
          m_is_write_mode = true;
          s_num_read_to_write++;
        }
      } else {
        // write
        if (((m_write_cnts == m_switch_th) || (m_write_buffer.size() == 0)) && (m_read_buffer.size() > 0)) {
          m_is_write_mode = false;
          m_write_cnts = 0;
          s_num_write_to_read++;
          std::cout << "switch to read at tick " << m_clk << std::endl;
        }
      }
    };

    bool schedule_request_fifo(ReqBuffer::iterator& req_it, ReqBuffer*& req_buffer) {
      bool request_found = false;
      if (req_it= m_scheduler->get_best_request(m_active_buffer); req_it != m_active_buffer.end()) {
        if (m_dram->check_ready(req_it->command, req_it->addr_vec)) {
          request_found = true;
          req_buffer = &m_active_buffer;
        }
        
      }

      if (!request_found) {
        if (m_priority_buffer.size() != 0) {
          req_buffer = &m_priority_buffer;
          req_it = m_priority_buffer.begin();
          req_it->command = m_dram->get_preq_command(req_it->final_command, req_it->addr_vec);
        
          request_found = m_dram->check_ready(req_it->command, req_it->addr_vec);
          if (!request_found & m_priority_buffer.size() != 0) {
            return false;
          }
        }

        if (!request_found) {
          set_write_mode();
          auto& buffer = m_is_write_mode ? m_write_buffer : m_read_buffer;
          if (req_it = m_scheduler->get_first_request(buffer); req_it != buffer.end()) {
            request_found = m_dram->check_ready(req_it->command, req_it->addr_vec);
            req_buffer = &buffer;
          }
        }
      }

      return request_found;
    }

    /**
     * @brief    Helper function to find a request to schedule from the buffers.
     * 
     */
    bool schedule_request(ReqBuffer::iterator& req_it, ReqBuffer*& req_buffer) {
      bool request_found = false;
      // 2.1    First, check the act buffer to serve requests that are already activating (avoid useless ACTs)
      if (req_it= m_scheduler->get_best_request(m_active_buffer); req_it != m_active_buffer.end()) {
        if (m_dram->check_ready(req_it->command, req_it->addr_vec)) {
          request_found = true;
          req_buffer = &m_active_buffer;
          std::cout << "issue from active buffer!" << std::endl;
        }
      }

      // 2.2    If no requests can be scheduled from the act buffer, check the rest of the buffers
      if (!request_found) {
        // 2.2.1    We first check the priority buffer to prioritize e.g., maintenance requests
        if (m_priority_buffer.size() != 0) {
          req_buffer = &m_priority_buffer;
          req_it = m_priority_buffer.begin();
          req_it->command = m_dram->get_preq_command(req_it->final_command, req_it->addr_vec);
          
          request_found = m_dram->check_ready(req_it->command, req_it->addr_vec);
          if (!request_found & m_priority_buffer.size() != 0) {
            return false;
          }
        }

        // 2.2.1    If no request to be scheduled in the priority buffer, check the read and write buffers.
        if (!request_found) {
          // Query the write policy to decide which buffer to serve
          set_write_mode();
          auto& buffer = m_is_write_mode ? m_write_buffer : m_read_buffer;
          if (req_it = m_scheduler->get_best_request(buffer); req_it != buffer.end()) {
            request_found = m_dram->check_ready(req_it->command, req_it->addr_vec);
            req_buffer = &buffer;
          }
        }
      }

      // 2.3 If we find a request to schedule, we need to check if it will close an opened row in the active buffer.
      if (request_found) {
        if (m_dram->m_command_meta(req_it->command).is_closing) {
          std::vector<Addr_t> rowgroup((req_it->addr_vec).begin(), (req_it->addr_vec).begin() + m_row_addr_idx);

          // Search the active buffer with the row address (inkl. banks, etc.)
          for (auto _it = m_active_buffer.begin(); _it != m_active_buffer.end(); _it++) {
            std::vector<Addr_t> _it_rowgroup(_it->addr_vec.begin(), _it->addr_vec.begin() + m_row_addr_idx);
            if (rowgroup == _it_rowgroup) {
              // Invalidate this scheduling outcome if we are to interrupt a request in the active buffer
              request_found = false;
            }
          }
        }
      }

      return request_found;
    }

};
  
}   // namespace Ramulator
