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

using Ramulator::Addr_t;

unsigned long long PAGE_SIZE = 1024;
unsigned long long BANK_GROUP_NUM = 4;
unsigned long long BANK_PER_GROUP = 4;
unsigned long long DATA_GRAND = 32;

unsigned long long BATCH_SIZE = 32; // # of reqs per batch
unsigned long long BATCH_NUM = 2; // # of batch
unsigned long long STEP = PAGE_SIZE * BANK_GROUP_NUM * BANK_PER_GROUP;

double NS = 1000000000.0;
unsigned long long GB = 1 << 30;

unsigned MAX_BAND = DATA_GRAND * 8 / 2; // Gb/s

std::vector<int> lats;

int main() {
    assert(BATCH_SIZE * DATA_GRAND <= STEP);

    YAML::Node config = Ramulator::Config::parse_config_file("../switch_HBM_config.yaml", {});
    auto frontend = Ramulator::Factory::create_frontend(config);
    auto memory_system = Ramulator::Factory::create_memory_system(config);

    frontend->connect_memory_system(memory_system);
    memory_system->connect_frontend(frontend);

    // Addr_t addr_start = (rand() % BATCH_NUM) * PAGE_SIZE;
    Addr_t addr_start = 0;
    unsigned long long total_size = BATCH_SIZE * BATCH_NUM * DATA_GRAND;
    unsigned long long total_req = BATCH_NUM * BATCH_SIZE;
    unsigned long long tick = 0;

    std::cout << "Simulation start" << std::endl;

    int batch_id = 0;
    int recv_req_callback = 0;
    int read_batch = 0;
    int write_batch = 0;

    while (batch_id < BATCH_NUM) {
        // std::cout << addr_start << std::endl;
        int type = (batch_id) % 2;
        // int type = 1;
        if (type == 0) {
            read_batch++;
        } else {
            write_batch++;
        }
        for (int i = 0; i < BATCH_SIZE; i++) {
            auto addr = addr_start + i * DATA_GRAND;
            frontend->receive_external_requests(type, addr, batch_id, [&](Ramulator::Request& req){
                recv_req_callback++;
                std::cout << "batch id: " << req.source_id << " " <<  req.depart << " " << req.type_id << std::endl;
                std::cout << recv_req_callback << std::endl;
                lats.push_back(req.depart - 18);
            });
        }
        addr_start += (16 * PAGE_SIZE);
        batch_id++;
    }

    assert(read_batch + write_batch == BATCH_NUM);

    while (true) {
        tick++;
        memory_system->tick();
        if (total_req == recv_req_callback) {
            break;
        }
    }

    auto bandwidth = total_size * 8 / (tick / NS) / GB;

    memory_system->finalize();
    std::cout << "Simulation end" << std::endl;
    std::cout << "batch size (in Byte): " << BATCH_SIZE * DATA_GRAND << " B" << std::endl; 
    std::cout << "total ticks: " << tick << std::endl;
    std::cout << "total data size: " << total_size << std::endl;
    std::cout << "Bandwidth: " << bandwidth << "Gb/s" << std::endl;
    std::cout << "Bandwidth usage: " << bandwidth / MAX_BAND * 100 << "%" << std::endl; 
    std::cout << "Total read batches: " << read_batch << std::endl;
    std::cout << "Total write batches: " << write_batch << std::endl;

    for (int i = 0; i < lats.size(); i++) {
        std::cout << lats[i] - 2 * i << std::endl;
    }

    return 0;
}
