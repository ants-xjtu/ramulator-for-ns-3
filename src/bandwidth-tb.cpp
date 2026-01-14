#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <ostream>
#include <vector>

#include "base/base.h"
#include "base/request.h"
#include "base/type.h"
#include "base/config.h"
#include "frontend/frontend.h"
#include "memory_system/memory_system.h"

#define READ 0
#define WRITE 1

using Ramulator::Addr_t;

int CHANNEL_NUM = 8;

unsigned long long PAGE_SIZE = 1024;
unsigned long long BANK_GROUP_NUM = 4;
unsigned long long BANK_PER_GROUP = 4;
unsigned long long DATA_GRAND = 32;

unsigned long long BATCH_SIZE = 32; // # of reqs per batch
unsigned long long BATCH_NUM = 64; // # of batch
unsigned long long STEP = BATCH_SIZE * DATA_GRAND;

double NS = 1000000000.0;
unsigned long long GB = 1 << 30;

unsigned MAX_BAND = CHANNEL_NUM * DATA_GRAND * 8 / 2; // Gb/s

int main() {
    assert(BATCH_SIZE * DATA_GRAND <= STEP);

    // init memory system
    YAML::Node config = Ramulator::Config::parse_config_file("../switch_HBM_config.yaml", {});
    auto frontend = Ramulator::Factory::create_frontend(config);
    auto memory_system = Ramulator::Factory::create_memory_system(config);
    frontend->connect_memory_system(memory_system);
    memory_system->connect_frontend(frontend);

    Addr_t addr_start = 0;
    unsigned long long total_size = BATCH_SIZE * BATCH_NUM * DATA_GRAND;
    unsigned long long total_req = BATCH_NUM * BATCH_SIZE;
    unsigned long long tick = 0;

    std::cout << "Simulation start" << std::endl;

    int batch_id = 0;
    int recv_req_callback = 0;
    int read_batch = 0;
    int write_batch = 0;

    int type = READ;
    std::vector<Ramulator::Request> batch;

    // set wakeup callback
    memory_system->set_wakeup_callback([&](int channel_id) {
        if (batch_id >= BATCH_NUM) {
            return;
        }

        std::cout << "wake up: " << batch_id << std::endl;

        if (type == READ) {
            read_batch++;
        } else {
            write_batch++;
        }

        for (int i = 0; i < CHANNEL_NUM; i++) {
            int ch = i;
            for (int j = 0; j < BATCH_SIZE; j++) {
                int ch = i;
                auto addr = addr_start + j * DATA_GRAND;
                batch.emplace_back(addr, type, batch_id, [&](Ramulator::Request& req){
                    recv_req_callback++;
                    // std::cout << "batch id: " << req.source_id << " " <<  req.depart << " " << req.type_id << std::endl;
                    std::cout << recv_req_callback << std::endl;
                });
            }
            memory_system->send_batch(batch, ch);
            batch.clear();
        }

        addr_start += CHANNEL_NUM * BATCH_SIZE;
        batch_id++;
        batch.clear();
    });

    std::cout << "send request" << std::endl;
    while (batch_id < BATCH_NUM) {
        // std::cout << addr_start << std::endl;
        // int type = (batch_id) % 2;
        
        if (type == READ) {
            read_batch++;
        } else {
            write_batch++;
        }

        bool success = true;
        for (int i = 0; i < CHANNEL_NUM; i++) {
            int ch = i;
            for (int j = 0; j < BATCH_SIZE; j++) {
                auto addr = addr_start + j * DATA_GRAND;
                batch.emplace_back(addr, type, batch_id, [&](Ramulator::Request& req){
                    recv_req_callback++;
                    // std::cout << "batch id: " << req.source_id << " " <<  req.depart << " " << req.type_id << std::endl;
                    std::cout << recv_req_callback << std::endl;
                });
            }
            success &= memory_system->send_batch(batch, ch);
            batch.clear();
        }
        
        if (!success) {
            break;
        }
 
        std::cout << "push out: " << batch_id << std::endl;
        addr_start += CHANNEL_NUM * BATCH_SIZE;
        batch_id++;
    }
    std::cout << "send request done" << std::endl;

    assert(read_batch + write_batch == BATCH_NUM);

    while (true) {
        tick++;
        memory_system->tick();
        if (total_req == recv_req_callback) {
            break;
        }
    }

    auto bandwidth = total_size * CHANNEL_NUM * 8 / (tick / NS) / GB;

    std::cout << std::endl;
    memory_system->finalize();
    std::cout << "Simulation end" << std::endl;
    std::cout << "batch size (in Byte) for each channel: " << BATCH_SIZE * DATA_GRAND << " B" << std::endl; 
    std::cout << "total ticks: " << tick << std::endl;
    std::cout << "total data size for each channel: " << total_size << std::endl;
    std::cout << "max bandwidth of all channels: " << MAX_BAND << "Gb/s" << std::endl;
    std::cout << "Bandwidth of all channels: " << bandwidth << "Gb/s" << std::endl;
    std::cout << "Bandwidth usage: " << bandwidth / MAX_BAND * 100 << "%" << std::endl; 
    std::cout << "Total read batches: " << read_batch << std::endl;
    std::cout << "Total write batches: " << write_batch << std::endl;

    return 0;
}
