#include <iostream>
#include <cstdlib>
#include <queue>
#include <unordered_map>
#include <cassert>
#include <fstream>

#include "base/base.h"
#include "base/type.h"
#include "base/config.h"
#include "frontend/frontend.h"
#include "memory_system/memory_system.h"

using Ramulator::Addr_t;

using namespace std;

const int buffer_num = 2 << 20; //2M buffers


typedef struct packet {
  int op_num = -1;
  int uid = -1;
  size_t read_start = 0;
  Addr_t addr;
} packet_t;


typedef struct buffer {
  int ref_cnt = -1;
  int buffer_id = -1;
  packet_t* packet;
  buffer(int ref, int id, packet_t* p)
    : ref_cnt(ref), buffer_id(id), packet(p)
  {}
} buffer_t;

int main() {
  int buffer_size = 2 << 10; //2K BUFFER SIZE
  int atomic_op = 32; //one write or read operation is 32B

  Addr_t max_addr = buffer_size * buffer_num;
  
  YAML::Node config = Ramulator::Config::parse_config_file("../switch_HBM_config.yaml", {});
  auto frontend = Ramulator::Factory::create_frontend(config);
  auto memory_system = Ramulator::Factory::create_memory_system(config);

  frontend->connect_memory_system(memory_system);
  memory_system->connect_frontend(frontend);

  srand(time(NULL));

  ofstream file1("switch-trace.txt");
  ofstream file2("req-trace.txt");
  
  vector<buffer_t> buffer_pool;
  unordered_map<int, buffer_t> assigned_pool;
  queue<packet_t*> packets; 
  
  for (int i = 0; i < buffer_num; i++) {
    buffer_pool.emplace_back(0, buffer_num - (i + 1), nullptr);
  }
  
  file1 << "Simulation start" << endl;
  file1 << "packet queue size: " << packets.size() << ", buffer pool size: " << buffer_pool.size() << " ,assigned pool size: " << assigned_pool.size()  << endl;
  time_t start = time(NULL);

  size_t clk = 0;
  size_t total_req = 0;
  size_t total_read = 0;
  size_t total_write = 0;
  size_t call_back_write = 0;
  size_t call_back_read = 0;
  size_t packet_read = 0;
  size_t call_back_packet = 0;
  size_t packet_write = 0;
  
  int id = 1;
  
  while (true) {
    clk++;

    if (clk <= 1000) {
      int type = rand() % 2;
    
      if (type == 1 && buffer_pool.empty()) {
        type = 0;
      }

      if (type == 0 && packets.empty()) {
        type = 1;
      }

      if ((type == 0 && packets.empty()) || (type == 1 && buffer_pool.empty())) {
        cout << "error" << endl;
        exit(0);
      }
    
      Addr_t addr;
      size_t op_num;
      packet_t* packet;
      int buffer_id;
    
      if (type == 0) {
        packet = packets.front();
        packets.pop();
        addr = packet->addr;
        op_num = packet->op_num;
        buffer_id = addr / buffer_size;
      } else {
        packet = new packet_t;
      
        auto buffer = buffer_pool.back();
        buffer_pool.pop_back();
        buffer_id = buffer.buffer_id;
        addr = buffer_id * buffer_size;
        op_num = rand() % 64 + 1;

        packet->addr = addr;
        packet->op_num = op_num;
        packet->uid = id++;
        packets.push(packet);

        buffer.packet = packet;
        buffer.ref_cnt = op_num;
        assigned_pool.insert({buffer_id, buffer});
      }
    
      total_req += op_num;
      if (type == 0) {
        total_read += op_num;
        packet->read_start = clk;
        packet_read++;
      } else {
        total_write += op_num;
        packet_write++;
      }

      if (type == 0) {
        file1 << "read packet id " << packet->uid << " at clock " << clk << " from addr(source id) " << addr << "(" << buffer_id << ")" << " with read reqs " << op_num << endl;
      } else {
        file1 << "write packet id " << packet->uid << " at clock " << clk << " to addr(source id) " << addr << "(" << buffer_id << ")" <<  " with write reqs " << op_num << endl;
      }
      for (int i = 0; i < op_num; i++) {
        Addr_t req_addr = addr + i * atomic_op;
        if (type == 0) {
          file2 << "send read req with source id " << buffer_id << " to addr " << req_addr << " at clock " << clk << endl;
        } else {
          file2 << "send write req with source id " << buffer_id << " to addr " << req_addr << " at clock " << clk << endl;
        }
        frontend->receive_external_requests(type, req_addr, buffer_id, [&](Ramulator::Request& req){
          int id = req.source_id;
          
          if (req.type_id == 0) {
            file2 << "call back from req id " << id << " at clock " << clk << " with type read and addr " << req.addr;
            call_back_read++;
            auto it = assigned_pool.find(id);
            buffer_t& buffer = it->second;
            packet_t* packet = buffer.packet;
            buffer.ref_cnt--;
            file2 << ", buffer ref " << buffer.ref_cnt << endl;
            if (buffer.ref_cnt == 0) {
              assigned_pool.erase(it);
              buffer.packet = nullptr;
              buffer_pool.push_back(buffer);
              file1 << "packet id: " << packet->uid << " read finished at clock " << clk << ", read latency  " << clk - packet->read_start << endl;
              call_back_packet++;
            }
          } else {
            file2 << "call back from req id " << id << " at clock " << clk << " with type write and addr " << req.addr << endl;
            call_back_write++;
          }
        });
      }
    }
    
    //printf("tick!\n");
    memory_system->tick();

    
    //printf("total read: %ld, call_back_read: %ld, call_back_write: %ld clk: %ld\n", total_read, call_back_read, call_back_write, clk);
    
    if (clk > 1000 && call_back_read == total_read)
      break;
    
  }
  
  time_t end = time(NULL);

  file1 << "Simulation end" << endl;
  
  
  //frontend->finalize();
  memory_system->finalize();

  file1 << "Simulated cycles: " << clk << endl;

  file1 << "total req: " << total_req << ", total read req: " << total_read << ", call back read req: " << call_back_read << endl;
  
  
  file1 << "total packets read: " << packet_read << ", call back packets read: " << call_back_packet << endl;

  file1 << "total packets write: " << packet_write << endl;
  
  file1 << "packet queue size: " << packets.size() << ", buffer pool size: " << buffer_pool.size() << ", assigned pool size: " << assigned_pool.size()  << endl;
  
  file1 << "Bandwidth: " << total_req * atomic_op / (clk / 1000000000.0) / 1024 / 1024 / 1024 << " GB/s" << endl;
  file1 << "Real Simulation time: " << end - start << " s" << endl;

  file1.close();
  file2.close();

  return 0;
}
